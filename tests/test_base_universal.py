import sys
from pathlib import Path

RAIZ = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(RAIZ / "scripts"))
import base_universal as bu  # noqa: E402

C_MINI = '''
static const Boton BOTONES[P_N] = {
    [P_POWER] = {"Encender / Apagar", "Power", false, {"power", "pwr", NULL}},
    [P_VOLUP] = {"Volumen +", "Vol_up", false, {"vol_up", "volume_up", NULL}},
    [P_UP] = {"Arriba", "Up", true, {"up", "nav_up", NULL}},
    [P_NETFLIX] = {"Netflix", "Netflix", false, {"netflix", NULL, NULL, NULL, NULL}},
};
'''


def senal(nombre, cmd, proto="NEC", addr="04 00 00 00"):
    return (f"#\nname: {nombre}\ntype: parsed\nprotocol: {proto}\n"
            f"address: {addr}\ncommand: {cmd} 00 00 00\n")


def raw(nombre, data):
    return f"#\nname: {nombre}\ntype: raw\nfrequency: 38000\nduty_cycle: 0.330000\ndata: {data}\n"


def escribir(p, *bloques):
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text("Filetype: IR signals file\nVersion: 1\n" + "".join(bloques))


def test_lee_los_botones_reales_de_delfinia():
    botones = bu.leer_botones((RAIZ / "delfinia" / "delfinia.c").read_text())
    canon = [b[0] for b in botones]
    assert {"Power", "Home", "Netflix", "Prime_video", "Up", "Ok"} <= set(canon)
    up = next(b for b in botones if b[0] == "Up")
    assert up[1] is True and "up" in up[2]


def test_coincide_igual_que_delfinia():
    botones = bu.leer_botones(C_MINI)
    up = next(b for b in botones if b[0] == "Up")
    vol = next(b for b in botones if b[0] == "Vol_up")
    assert bu.coincide("UP", up) and not bu.coincide("Vol_up", up)
    assert bu.coincide("VOLUME_UP", vol)


def test_genera_por_marca_sin_repetir_y_mas_comunes_primero(tmp_path):
    base = tmp_path / "base"
    tv = base / "Televisores" / "LG"
    escribir(tv / "a.ir", senal("Power", "08"), senal("Netflix", "56"), senal("Vol_up", "02"))
    escribir(tv / "b.ir", senal("POWER", "08"), senal("Netflix", "56"), senal("Netflix", "56"))
    escribir(tv / "c.ir", senal("Power", "08"), senal("Netflix", "99"), senal("Up", "40"))
    escribir(tv / "sub" / "d.ir", senal("Power", "0C", proto="RC5", addr="00 00 00 00"))
    escribir(base / "Televisores" / "suelto.ir", senal("Power", "AA"))

    resumen = bu.generar(base, tmp_path / "out", C_MINI)
    lg = (tmp_path / "out" / "Televisores" / "LG.ir").read_text()
    sig = bu.leer_ir(lg)
    nombres = [(s["name"], s["command"]) for s in sig]
    # Power: 08 (3 mandos) antes que RC5 0C (1); Netflix 56 (2 mandos, contado 1 vez por mando) antes que 99
    assert nombres == [("Power", "08 00 00 00"), ("Power", "0C 00 00 00"), ("Vol_up", "02 00 00 00"),
                       ("Up", "40 00 00 00"), ("Netflix", "56 00 00 00"), ("Netflix", "99 00 00 00")]
    assert (tmp_path / "out" / "Televisores" / "Varios.ir").exists()
    assert resumen[("Televisores", "LG")] == 6


def test_raw_solo_si_no_hay_parsed(tmp_path):
    base = tmp_path / "base"
    escribir(base / "Televisores" / "X" / "a.ir", raw("Netflix", "9000 4500 560"), senal("Power", "01"),
             raw("Power", "1 2 3"))
    escribir(base / "Televisores" / "X" / "b.ir", raw("Netflix", "9000 4500 560"))
    bu.generar(base, tmp_path / "out", C_MINI)
    sig = bu.leer_ir((tmp_path / "out" / "Televisores" / "X.ir").read_text())
    assert [(s["name"], s["type"]) for s in sig] == [("Power", "parsed"), ("Netflix", "raw")]


def test_categoria_y_marca():
    assert bu.categoria_y_marca(("TVs", "LG", "a.ir")) == ("Televisores", "LG")
    assert bu.categoria_y_marca(("Televisores", "LG", "Serie", "a.ir")) == ("Televisores", "LG")
    assert bu.categoria_y_marca(("Varios_por_marca", "3", "3M", "a.ir")) == ("Varios_por_marca", "3M")
    assert bu.categoria_y_marca(("_Converted_", "CSV", "G", "Geniatech", "x", "a.ir")) == \
        ("Varios_por_marca", "Geniatech")
    assert bu.categoria_y_marca(("Televisores", "a.ir")) == ("Televisores", "Varios")
    assert bu.categoria_y_marca(("a.ir",)) is None


def test_junta_varias_bases_y_une_la_misma_marca(tmp_path):
    escribir(tmp_path / "b1" / "Televisores" / "LG" / "a.ir", senal("Power", "08"))
    escribir(tmp_path / "b2" / "TVs" / "lg" / "b.ir", senal("Power", "08"), senal("Netflix", "56"))
    resumen = bu.generar([tmp_path / "b1", tmp_path / "b2"], tmp_path / "out", C_MINI)
    assert resumen == {("Televisores", "LG"): 2}
    sig = bu.leer_ir((tmp_path / "out" / "Televisores" / "LG.ir").read_text())
    assert [s["name"] for s in sig] == ["Power", "Netflix"]


def test_indice_por_boton(tmp_path):
    base = tmp_path / "base"
    escribir(base / "Televisores" / "LG" / "a.ir", senal("Power", "08"), senal("Netflix", "56"))
    escribir(base / "Televisores" / "Sony" / "b.ir", senal("Power", "15", "SIRC", "01 00 00 00"),
             senal("Power", "2E", "SIRC", "01 00 00 00"))
    bu.generar(base, tmp_path / "out", C_MINI)
    idx = tmp_path / "out" / "Televisores" / "_botones"
    assert (idx / "Power.txt").read_text() == "Sony\nLG\n"  # Sony tiene 2 codigos de Power
    assert (idx / "Netflix.txt").read_text() == "LG\n"
    assert (idx / "Up.txt").read_text() == ""  # nadie lo tiene: vacio
