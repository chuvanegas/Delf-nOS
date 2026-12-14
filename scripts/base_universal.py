#!/usr/bin/env python3
"""Arma la BASE UNIVERSAL de DelfinIA: por cada tipo de equipo y marca, todos los
codigos conocidos de cada boton (Power, Home, Netflix, Prime, flechas...), SIN
REPETIR y con los mas comunes primero.

Sirve para controles que no se pueden leer por IR (LG Magic Remote, Samsung
SmartRemote y otros por Bluetooth): el equipo igual acepta los codigos IR de su
marca, y DelfinIA los prueba de esta base antes que de la base completa.

Uso:  python3 base_universal.py <destino> <base_infrared> [<otra_base> ...] [--c delfinia.c]
  destino:       carpeta donde se escribe <Categoria>/<Marca>.ir
  base_infrared: carpetas con <Categoria>/<Marca>/...*.ir (mandos_extra/infrared, un clon de
                 Flipper-IRDB, lo convertido por fuentes_ir.py...). Se juntan todas; las
                 categorias en ingles de Flipper-IRDB pasan al espanol y la misma marca escrita
                 distinto ("LG", "lg") queda en un solo archivo.
  delfinia.c:    de ahi se leen los botones y sus sinonimos (una sola fuente de verdad)

Reglas:
- Los nombres de boton se reconocen igual que en DelfinIA (tabla BOTONES de delfinia.c).
- Codigos "parsed" (protocolo + direccion + comando): todos los distintos, ordenados por
  en cuantos mandos de esa marca aparecen.
- Codigos RAW (capturas crudas): solo si la marca no tiene ningun parsed para ese boton,
  y como mucho MAX_RAW, porque suelen ser capturas sucias.
"""
import re
import sys
from collections import Counter, defaultdict
from pathlib import Path

MAX_RAW = 3
AQUI = Path(__file__).resolve().parent
DELFINIA_C = AQUI.parent / "delfinia" / "delfinia.c"


def leer_botones(c_texto):
    """[(canon, exact, [sinonimos])] desde la tabla BOTONES de delfinia.c, en orden."""
    patron = re.compile(
        r'\[P_\w+\]\s*=\s*\{\s*"[^"]*"\s*,\s*"([^"]+)"\s*,\s*(true|false)\s*,\s*\{([^}]*)\}')
    botones = []
    for canon, exact, syns in patron.findall(c_texto):
        lista = [s for s in re.findall(r'"([^"]*)"', syns)]
        botones.append((canon, exact == "true", lista))
    return botones


def coincide(nombre, boton):
    """Igual que coincide() de delfinia.c."""
    _canon, exact, syns = boton
    b = nombre.lower()[:47]
    return any((b == s) if exact else (s in b) for s in syns)


def leer_ir(texto):
    """Senales de un .ir de Flipper: lista de dicts con las claves del archivo."""
    senales, actual = [], None
    for linea in texto.splitlines():
        linea = linea.strip()
        if not linea or linea.startswith("#"):
            continue
        if ":" not in linea:
            continue
        clave, valor = linea.split(":", 1)
        clave, valor = clave.strip(), valor.strip()
        if clave == "name":
            actual = {"name": valor}
            senales.append(actual)
        elif actual is not None:
            actual[clave] = valor
    return senales


def clave_parsed(s):
    """(protocolo, direccion, comando) normalizados, o None si no es una senal parsed valida."""
    if s.get("type") != "parsed" or not all(k in s for k in ("protocol", "address", "command")):
        return None
    return (s["protocol"], s["address"].upper(), s["command"].upper())


def clave_raw(s):
    if s.get("type") != "raw" or "data" not in s:
        return None
    return (s.get("frequency", "38000"), s.get("duty_cycle", "0.330000"), s["data"])


# Categorias de Flipper-IRDB (ingles) -> nombres de la base de DelfinOS / DelfinIA
CATEGORIAS = {
    "ACs": "Aires_Acondicionados", "Air_Purifiers": "Purificadores_de_Aire",
    "Audio_and_Video_Receivers": "Receptores_AV", "Bidet": "Bidets", "Blu-Ray": "BluRay",
    "CCTV": "Camaras_Seguridad", "CD_Players": "Reproductores_CD",
    "Cable_Boxes": "Decodificadores_Cable", "Cameras": "Camaras", "Car_Multimedia": "Equipo_de_Auto",
    "Clocks": "Relojes", "Computers": "Computadoras", "Consoles": "Consolas",
    "Converters": "Convertidores", "DVB-T": "Decodificadores_TDT", "DVD_Players": "Reproductores_DVD",
    "Digital_Signs": "Carteles_Digitales", "Dust_Collectors": "Colectores_de_Polvo",
    "Fans": "Ventiladores", "Fireplaces": "Chimeneas", "Handicap_Ceiling_Lifts": "Elevadores",
    "Head_Units": "Equipo_de_Auto", "Heaters": "Calentadores", "Humidifiers": "Humidificadores",
    "KVMs": "KVM", "LED_Lighting": "Iluminacion_LED", "Miscellaneous": "Varios",
    "Monitors": "Monitores", "Picture_Frames": "Marcos_Digitales", "Projectors": "Proyectores",
    "SoundBars": "Barras_de_Sonido", "Speakers": "Parlantes",
    "Streaming_Devices": "Dispositivos_Streaming", "TV_Tuner": "Sintonizadores_TV",
    "TVs": "Televisores", "Touchscreen_Displays": "Pantallas_Tactiles",
    "Toys": "Juguetes_a_Control", "Universal_TV_Remotes": "Televisores",
    "Vacuum_Cleaners": "Aspiradoras", "Videoconferencing": "Videoconferencia",
    "Whiteboards": "Pizarras_Digitales", "Window_cleaners": "Limpiavidrios",
    "_Converted_": "Varios_por_marca",
}
# Carpetas que solo agrupan (por letra o por formato de origen), no son marcas
_INDICES = {"csv", "ir_plus", "pronto", "other", "0-9"}


def categoria_y_marca(rel):
    """Partes de la ruta relativa de un .ir -> (categoria, marca) o None."""
    if len(rel) < 2 or rel[0].startswith((".", "_LEEME")):
        return None
    categoria = CATEGORIAS.get(rel[0], rel[0])
    resto = list(rel[1:-1])  # carpetas entre la categoria y el archivo
    while len(resto) > 1 and (len(resto[0]) == 1 or resto[0].lower() in _INDICES):
        resto.pop(0)
    marca = resto[0] if resto else "Varios"
    return categoria, marca


def clave_marca(marca):
    return re.sub(r"[^a-z0-9]", "", marca.lower()) or marca


def recolectar(bases, botones):
    """{categoria: {marca: {canon: (Counter parsed, Counter raw)}}}"""
    if isinstance(bases, (str, Path)):
        bases = [bases]
    datos = defaultdict(lambda: defaultdict(lambda: defaultdict(lambda: (Counter(), Counter()))))
    nombres = {}  # (categoria, clave_marca) -> como se escribe (el primero que aparece)
    for ir, rel in ((ir, ir.relative_to(b).parts) for b in bases for ir in sorted(Path(b).rglob("*.ir"))):
        cm = categoria_y_marca(rel)
        if not cm:
            continue
        categoria, marca = cm
        marca = nombres.setdefault((categoria, clave_marca(marca)), marca)
        senales = leer_ir(ir.read_text(encoding="utf-8", errors="ignore"))
        vistos = set()  # un mando cuenta una sola vez por codigo y boton
        for s in senales:
            for boton in botones:
                if not coincide(s["name"], boton):
                    continue
                canon = boton[0]
                kp, kr = clave_parsed(s), clave_raw(s)
                if kp and (canon, kp) not in vistos:
                    vistos.add((canon, kp))
                    datos[categoria][marca][canon][0][kp] += 1
                elif kr and (canon, kr) not in vistos:
                    vistos.add((canon, kr))
                    datos[categoria][marca][canon][1][kr] += 1
    return datos


def _orden(counter):
    return sorted(counter.items(), key=lambda kv: (-kv[1], kv[0]))


def texto_marca(categoria, marca, por_boton, botones):
    lineas = ["Filetype: IR signals file", "Version: 1",
              f"# DelfinOS Universal - {categoria} / {marca}",
              "# Todos los codigos conocidos por boton, sin repetir; primero los mas comunes."]
    total = 0
    for canon, _exact, _syns in botones:  # orden de botones = el de DelfinIA
        if canon not in por_boton:
            continue
        parsed, raw = por_boton[canon]
        for (proto, addr, cmd), n in _orden(parsed):
            lineas += ["#", f"name: {canon}", "type: parsed",
                       f"protocol: {proto}", f"address: {addr}", f"command: {cmd}"]
            total += 1
        if not parsed:
            for (freq, duty, data), n in _orden(raw)[:MAX_RAW]:
                lineas += ["#", f"name: {canon}",
                           "type: raw", f"frequency: {freq}", f"duty_cycle: {duty}", f"data: {data}"]
                total += 1
    return "\n".join(lineas) + "\n", total


def generar(bases, destino, c_texto):
    botones = leer_botones(c_texto)
    datos = recolectar(bases, botones)
    destino = Path(destino)
    resumen = {}
    for categoria, marcas in sorted(datos.items()):
        por_boton_marcas = defaultdict(list)  # canon -> [(codigos, archivo)]
        for marca, por_boton in sorted(marcas.items()):
            texto, total = texto_marca(categoria, marca, por_boton, botones)
            if not total:
                continue
            seguro = re.sub(r'[\\/:*?"<>|]', "_", marca)
            f = destino / categoria / f"{seguro}.ir"
            f.parent.mkdir(parents=True, exist_ok=True)
            f.write_text(texto, encoding="utf-8")
            resumen[(categoria, marca)] = total
            for canon, (parsed, raw) in por_boton.items():
                n = len(parsed) or min(len(raw), MAX_RAW)
                if n:
                    por_boton_marcas[canon].append((n, seguro))
        escribir_indice(destino / categoria, botones, por_boton_marcas)
    return resumen


def escribir_indice(carpeta, botones, por_boton_marcas):
    """<Categoria>/_botones/<Boton>.txt: las marcas que TIENEN ese boton (una por linea,
    las de mas codigos primero). DelfinIA abre solo esas en vez de todos los archivos;
    si el boton no existe en la categoria, el archivo queda vacio y termina al instante."""
    if not carpeta.is_dir():
        return
    idx = carpeta / "_botones"
    idx.mkdir(exist_ok=True)
    for canon, _exact, _syns in botones:
        lista = sorted(por_boton_marcas.get(canon, []), key=lambda t: (-t[0], t[1].lower()))
        (idx / f"{canon}.txt").write_text("".join(f"{m}\n" for _, m in lista), encoding="utf-8")


def main(argv):
    c_path = DELFINIA_C
    if "--c" in argv:
        i = argv.index("--c")
        c_path = Path(argv[i + 1])
        argv = argv[:i] + argv[i + 2:]
    if len(argv) < 2:
        print(__doc__)
        return 1
    resumen = generar(argv[1:], argv[0], c_path.read_text(encoding="utf-8"))
    cats = Counter(c for c, _ in resumen)
    print(f"Base universal: {len(resumen)} marcas, {sum(resumen.values())} codigos")
    for c, n in sorted(cats.items()):
        print(f"  {c}: {n} marcas")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
