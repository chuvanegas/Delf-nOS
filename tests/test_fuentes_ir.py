import sys
from pathlib import Path

RAIZ = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(RAIZ / "scripts"))
import fuentes_ir as fi  # noqa: E402


def test_nombres_de_boton():
    assert fi.nombre_boton("KEY_POWER") == "POWER"
    assert fi.nombre_boton("CURSOR UP") == "Up"
    assert fi.nombre_boton("Volume +") == "Vol_up"
    assert fi.nombre_boton("CH-") == "Ch_prev"
    assert fi.nombre_boton("Netflix") == "Netflix"
    assert fi.nombre_boton("  ") is None


def test_categorias():
    assert fi.categoria_irdb("TV") == "Televisores"
    assert fi.categoria_irdb("Unknown_TV") == "Televisores"
    assert fi.categoria_irdb("Plasma") == "Televisores"
    assert fi.categoria_irdb("HDTV Tuner") == "Sintonizadores_TV"
    assert fi.categoria_irdb("DVD Player") == "Reproductores_DVD"
    assert fi.categoria_irdb("Video Projector") == "Proyectores"
    assert fi.categoria_irdb("Satellite") == "Decodificadores_Cable"
    assert fi.categoria_irdb("Receiver") == "Receptores_AV"
    assert fi.categoria_irdb("Unknown_lircd.conf") == "Varios"


def test_conversiones_validadas_contra_flipper_irdb():
    # LG TV Power: NEC 04 / 08
    assert fi.convertir("NEC1", 4, -1, 8) == fi._parsed("NEC", 4, 8)
    assert fi.convertir("NEC", 4, 251, 8)["protocol"] == "NEC"
    # NEC extendido: direccion de 16 bits, comando con su complemento
    s = fi.convertir("NEC", 4, 244, 8)
    assert (s["protocol"], s["address"], s["command"]) == ("NECext", "04 F4 00 00", "08 F7 00 00")
    # Samsung
    assert fi.convertir("NECx2", 7, 7, 2) == fi._parsed("Samsung32", 7, 2)
    # Panasonic TV Power -> Kaseikyo 80 02 20 00 / D0 03 00 00 (igual que Flipper-IRDB)
    s = fi.convertir("Panasonic", 128, 0, 61)
    assert (s["address"], s["command"]) == ("80 02 20 00", "D0 03 00 00")
    assert fi.convertir("RC5", 0, -1, 70) == fi._parsed("RC5X", 0, 6)
    assert fi.convertir("Sony20", 26, 226, 21)["address"] == "5A 1C 00 00"
    assert fi.convertir("XYZ", 1, 2, 3) is None


def test_raw_generado_empieza_con_marca_y_alterna():
    s = fi.convertir("JVC", 3, -1, 23)
    datos = [int(x) for x in s["data"].split()]
    assert s["type"] == "raw" and datos[:2] == [8400, 4200]
    assert len(datos) % 2 == 1  # termina en marca
    assert all(x > 0 for x in datos)


def test_convertir_irdb_escribe_por_categoria_y_marca(tmp_path):
    codes = tmp_path / "codes" / "LG" / "TV"
    codes.mkdir(parents=True)
    (codes / "4,-1.csv").write_text(
        "functionname,protocol,device,subdevice,function\n"
        "POWER,NEC1,4,-1,8\nNETFLIX,NEC1,4,-1,86\nRARO,Desconocido,1,1,1\n")
    a, n = fi.convertir_irdb(tmp_path / "codes", tmp_path / "out")
    assert (a, n) == (1, 2)
    texto = (tmp_path / "out" / "Televisores" / "LG" / "TV_4_-1.ir").read_text()
    assert "name: NETFLIX" in texto and "command: 56 00 00 00" in texto
