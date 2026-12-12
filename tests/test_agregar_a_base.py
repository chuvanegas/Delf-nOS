import sys
from pathlib import Path

RAIZ = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(RAIZ / "scripts"))
sys.path.insert(0, str(RAIZ / "tests"))
import agregar_a_base as ab  # noqa: E402
from test_base_universal import escribir, senal  # noqa: E402


def test_agrega_solo_mandos_con_codigos_nuevos_sin_pisar(tmp_path):
    base, f = tmp_path / "base", tmp_path / "fuente"
    escribir(base / "Televisores" / "SAMSUNG" / "a.ir", senal("Power", "02", "Samsung32", "07 00 00 00"))
    original = (base / "Televisores" / "SAMSUNG" / "a.ir").read_text()
    # repetido: mismo codigo -> no entra
    escribir(f / "TVs" / "Samsung" / "viejo.ir", senal("POWER", "02", "Samsung32", "07 00 00 00"))
    # trae un codigo nuevo -> entra completo, en la carpeta que ya existe, sin pisar a.ir
    escribir(f / "TVs" / "Samsung" / "a.ir", senal("Power", "02", "Samsung32", "07 00 00 00"),
             senal("Netflix", "F3", "Samsung32", "07 00 00 00"))
    # marca nueva en Varios_por_marca -> va bajo su letra
    escribir(f / "_Converted_" / "CSV" / "Z" / "Zenith" / "z.ir", senal("Power", "11"))
    r = ab.agregar(base, [f], copia=tmp_path / "copia")
    assert r == {"agregados": 2, "repetidos": 1, "codigos_nuevos": 2}
    assert (base / "Televisores" / "SAMSUNG" / "a.ir").read_text() == original
    assert "Netflix" in (base / "Televisores" / "SAMSUNG" / "a_2.ir").read_text()
    assert (base / "Varios_por_marca" / "Z" / "Zenith" / "z.ir").exists()
    assert sorted(p.relative_to(tmp_path / "copia").as_posix()
                  for p in (tmp_path / "copia").rglob("*.ir")) == \
        ["Televisores/SAMSUNG/a_2.ir", "Varios_por_marca/Z/Zenith/z.ir"]


def test_segunda_fuente_no_repite_lo_que_trajo_la_primera(tmp_path):
    base = tmp_path / "base"
    escribir(base / "Televisores" / "LG" / "a.ir", senal("Power", "08"))
    escribir(tmp_path / "f1" / "Televisores" / "LG" / "b.ir", senal("Home", "7C"))
    escribir(tmp_path / "f2" / "TVs" / "lg" / "c.ir", senal("Home", "7C"))
    r = ab.agregar(base, [tmp_path / "f1", tmp_path / "f2"])
    assert r["agregados"] == 1 and r["repetidos"] == 1
    assert not (base / "Televisores" / "lg").exists()
