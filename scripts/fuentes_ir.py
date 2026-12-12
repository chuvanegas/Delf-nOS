#!/usr/bin/env python3
"""Convierte otras bases publicas de codigos IR al formato .ir del Flipper, para que
base_universal.py las junte con la base de DelfinOS.

Uso:
  python3 fuentes_ir.py irdb <irdb/codes> <destino>
      probonopd/irdb (CSV: functionname,protocol,device,subdevice,function), miles de
      equipos que no estan en Flipper-IRDB. Escribe <Categoria>/<Marca>/<Tipo>_<D>_<S>.ir
  python3 fuentes_ir.py universales <carpeta_assets> <etiqueta> <destino>
      Las listas "Mando universal" de un firmware (tv.ir, audio.ir, ac.ir...).
      Escribe <Categoria>/Universal/<etiqueta>_<archivo>.ir

Cada conversion de protocolo se valido contra Flipper-IRDB: los mismos equipos dan
los mismos codigos (ver tests/test_fuentes_ir.py).
"""
import csv
import re
import sys
from pathlib import Path

# ---------- nombres de boton ----------

_ALIAS = {
    "Up": {"cursor_up", "arrow_up", "up_arrow", "menu_up", "dpad_up", "direction_up", "up_key"},
    "Down": {"cursor_down", "arrow_down", "down_arrow", "menu_down", "dpad_down", "direction_down",
             "cursor_dn", "down_key"},
    "Left": {"cursor_left", "arrow_left", "left_arrow", "menu_left", "dpad_left", "direction_left",
             "left_key"},
    "Right": {"cursor_right", "arrow_right", "right_arrow", "menu_right", "dpad_right",
              "direction_right", "right_key"},
    "Ok": {"cursor_enter", "cursor_ok", "ok_select", "menu_select", "center", "enter_ok",
           "select_enter", "okay"},
    "Power": {"on_off", "onoff", "on-off", "standby_on", "pwr_toggle"},
    "Vol_up": {"volume+", "vol+", "volume_plus", "vol_plus", "volup"},
    "Vol_dn": {"volume-", "vol-", "volume_minus", "vol_minus", "volume_dn", "voldown"},
    "Ch_next": {"channel+", "ch+", "channel_plus", "ch_plus", "program_up", "prog+", "pg_up",
                "page_up"},
    "Ch_prev": {"channel-", "ch-", "channel_minus", "ch_minus", "program_down", "prog-", "pg_down",
                "page_down"},
}
_ALIAS_INV = {a: canon for canon, alias in _ALIAS.items() for a in alias}


def nombre_boton(fn):
    """'KEY_VOLUMEUP' / 'CURSOR UP' / 'Volume +' -> nombre que DelfinIA reconoce."""
    n = re.sub(r"^(KEY|BTN|BUTTON)[_ ]+", "", fn.strip(), flags=re.I)
    n = re.sub(r"\s*([+-])$", r"\1", n)  # "Volume +" -> "Volume+"
    n = re.sub(r"[^A-Za-z0-9+\-]+", "_", n).strip("_")
    if not n:
        return None
    return _ALIAS_INV.get(n.lower(), n)


# ---------- categorias ----------

def categoria_irdb(tipo):
    t = tipo.lower()
    reglas = [
        (("air cond", "airco", "a/c", "aircon", "air_cond", "climat"), "Aires_Acondicionados"),
        (("fan",), "Ventiladores"),
        (("light", "lamp", "led"), "Iluminacion_LED"),
        (("projector", "beamer"), "Proyectores"),
    ]
    for claves, cat in reglas:
        if any(c in t for c in claves):
            return cat
    if "tuner" in t and "tv" in t:
        return "Sintonizadores_TV"
    if re.search(r"(^|[^a-z])(tv|hdtv|lcd|plasma|television|oled|qled)([^a-z]|$)", t) or t.endswith("tv"):
        return "Televisores"
    reglas = [
        (("monitor", "display"), "Monitores"),
        (("blu",), "BluRay"),
        (("dvd",), "Reproductores_DVD"),
        (("laser",), "Laserdisc"),
        (("vcr", "vhs", "video recorder"), "VCR"),
        (("minidisc", "mini disc"), "MiniDisc"),
        (("sat", "dss", "dvb", "cable", "dvr", "tivo", "set top", "settop", "stb", "pvr", "decoder"),
         "Decodificadores_Cable"),
        (("receiver", "amp", "surround", "processor", "tuner", "pre-amp", "preamp", "cassette", "tape",
          "deck", "karaoke", "mini system", "radio", "hifi", "hi-fi", "stereo"), "Receptores_AV"),
        (("speaker", "sound", "subwoofer"), "Barras_de_Sonido"),
        (("mp3", "ipod", "media", "music", "stream", "roku", "apple"), "Multimedia"),
        (("camera",), "Camaras"),
        (("vacuum", "robot"), "Aspiradoras"),
        (("heater",), "Calentadores"),
        (("computer", "pc", "laptop"), "Computadoras"),
    ]
    for claves, cat in reglas:
        if any(c in t for c in claves):
            return cat
    if re.search(r"(^|[^a-z])cd", t):
        return "Reproductores_CD"
    return "Varios"


# ---------- protocolos ----------

def _hex4(v):
    return " ".join(f"{(v >> (8 * i)) & 0xFF:02X}" for i in range(4))


def _parsed(proto, addr, cmd):
    return {"type": "parsed", "protocol": proto, "address": _hex4(addr), "command": _hex4(cmd)}


def _bits(valor, n):
    return [(valor >> i) & 1 for i in range(n)]  # LSB primero


def _pulsos(bits, marca, cero, uno):
    out = []
    for b in bits:
        out += [marca, uno if b else cero]
    return out


def _raw(freq, data):
    return {"type": "raw", "frequency": str(freq), "duty_cycle": "0.330000",
            "data": " ".join(str(x) for x in data)}


def convertir(proto, D, S, F):
    """Una fila de irdb -> senal del Flipper (dict) o None si no hay equivalente."""
    p = proto.strip()
    if p in ("NEC", "NEC1", "NEC2", "NEC1-y1", "NEC1-y2", "NEC1-y3", "NEC2-y1", "NEC2-y2"):
        if S < 0 or S == 255 - D:
            return _parsed("NEC", D, F)
        return _parsed("NECext", D | (S << 8), F | ((255 - F) << 8))
    if p in ("NECx1", "NECx2"):
        return _parsed("Samsung32", D, F) if S < 0 or S == D else None
    if p == "RC5":
        return _parsed("RC5", D, F) if F < 64 else _parsed("RC5X", D, F - 64)
    if p == "RC6":
        return _parsed("RC6", D, F)
    if p == "Sony12":
        return _parsed("SIRC", D, F)
    if p == "Sony15":
        return _parsed("SIRC15", D, F)
    if p == "Sony20":
        return _parsed("SIRC20", D | (max(S, 0) << 5), F)
    if p == "Panasonic":
        s = max(S, 0)
        return _parsed("Kaseikyo", ((F >> 6) << 24) | 0x200200 | (D & 0xF0) | (s & 0x0F),
                       (s >> 4) | ((F & 0x3F) << 4))
    if p == "RCA":
        return _parsed("RCA", D, F)
    if p == "Pioneer":
        return _parsed("Pioneer", D, F)
    if p == "Aiwa":
        return _parsed("NEC42", D | (max(S, 0) << 8), F)
    if p == "JVC":  # {38k,525}<1,-1|1,-3>(16,-8,D:8,F:8,1,-45,(D:8,F:8,1,-45)+)
        trama = _pulsos(_bits(D, 8) + _bits(F, 8), 526, 526, 1574) + [526]
        return _raw(38000, [8400, 4200] + trama + [22000] + trama)
    if p == "Denon":  # {38k,264}<1,-3|1,-7>(D:5,F:8,0:2,1,-165,D:5,~F:8,3:2,1,-165)+
        t1 = _pulsos(_bits(D, 5) + _bits(F, 8) + [0, 0], 264, 792, 1848) + [264]
        t2 = _pulsos(_bits(D, 5) + _bits(255 - F, 8) + [1, 1], 264, 792, 1848) + [264]
        return _raw(38000, t1 + [43560] + t2)
    if p == "Mitsubishi":  # {32.6k,300}<1,-3|1,-7>(D:8,F:8,1,-80)+
        t = _pulsos(_bits(D, 8) + _bits(F, 8), 300, 900, 2100) + [300]
        return _raw(32600, t + [24000] + t)
    return None


# ---------- escritura ----------

def texto_ir(senales):
    lineas = ["Filetype: IR signals file", "Version: 1"]
    for nombre, s in senales:
        lineas += ["#", f"name: {nombre}", f"type: {s['type']}"]
        if s["type"] == "parsed":
            lineas += [f"protocol: {s['protocol']}", f"address: {s['address']}",
                       f"command: {s['command']}"]
        else:
            lineas += [f"frequency: {s['frequency']}", f"duty_cycle: {s['duty_cycle']}",
                       f"data: {s['data']}"]
    return "\n".join(lineas) + "\n"


def _seguro(t):
    return re.sub(r"[^A-Za-z0-9._+-]+", "_", t).strip("_") or "x"


def convertir_irdb(codes, destino):
    codes, destino = Path(codes), Path(destino)
    archivos = senales_total = 0
    for f in sorted(codes.rglob("*.csv")):
        rel = f.relative_to(codes).parts
        if len(rel) < 3:
            continue
        marca, tipo = rel[0], rel[1]
        senales = []
        with f.open(encoding="utf-8", errors="ignore", newline="") as fh:
            for fila in csv.reader(fh):
                if len(fila) < 5 or fila[0] == "functionname":
                    continue
                try:
                    D, S, F = int(fila[2]), int(fila[3]), int(fila[4])
                except ValueError:
                    continue
                nombre = nombre_boton(fila[0])
                s = convertir(fila[1], D, S, F) if nombre else None
                if s:
                    senales.append((nombre, s))
        if not senales:
            continue
        salida = destino / categoria_irdb(tipo) / _seguro(marca) / f"{_seguro(tipo)}_{_seguro(f.stem)}.ir"
        salida.parent.mkdir(parents=True, exist_ok=True)
        salida.write_text(texto_ir(senales), encoding="utf-8")
        archivos += 1
        senales_total += len(senales)
    return archivos, senales_total


CATEGORIA_UNIVERSAL = {
    "tv": "Televisores", "audio": "Barras_de_Sonido", "ac": "Aires_Acondicionados",
    "projector": "Proyectores", "projectors": "Proyectores", "fans": "Ventiladores",
    "leds": "Iluminacion_LED", "monitor": "Monitores", "bluray_dvd": "Reproductores_DVD",
    "digital_sign": "Carteles_Digitales",
}


def copiar_universales(assets, etiqueta, destino):
    n = 0
    for f in sorted(Path(assets).glob("*.ir")):
        cat = CATEGORIA_UNIVERSAL.get(f.stem.lower())
        if not cat:
            continue
        salida = Path(destino) / cat / "Universal" / f"{_seguro(etiqueta)}_{f.name}"
        salida.parent.mkdir(parents=True, exist_ok=True)
        salida.write_bytes(f.read_bytes())
        n += 1
    return n


def main(argv):
    if len(argv) >= 3 and argv[0] == "irdb":
        a, s = convertir_irdb(argv[1], argv[2])
        print(f"irdb: {a} mandos convertidos, {s} codigos")
        return 0
    if len(argv) >= 4 and argv[0] == "universales":
        n = copiar_universales(argv[1], argv[2], argv[3])
        print(f"universales {argv[2]}: {n} listas")
        return 0
    print(__doc__)
    return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
