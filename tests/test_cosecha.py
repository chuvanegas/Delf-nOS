import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "firmware"))
import cosecha as c  # noqa: E402

CODIGO = "\n".join(f"    int variable_numero_{i} = calcular_algo({i}, {i * 7});" for i in range(60))


def app(raiz, carpeta, appid, nombre, categoria="Tools", codigo=CODIGO, tipo="EXTERNAL", extra=""):
    d = raiz / carpeta
    d.mkdir(parents=True)
    cat = f'    fap_category="{categoria}",\n' if categoria is not None else ""
    (d / "application.fam").write_text(
        f'{extra}App(\n    appid="{appid}",\n    name="{nombre}",\n'
        f'    apptype=FlipperAppType.{tipo},\n{cat})\n')
    if codigo:
        (d / "main.c").write_text(codigo)
    return d


def test_lee_manifiesto_con_varias_apps_y_comillas_simples(tmp_path):
    plugin = "App(\n    appid='plug',\n    apptype=FlipperAppType.PLUGIN,\n)\n"
    d = app(tmp_path, "x", "mi_app", "Mi App", extra=plugin)
    a = c.leer_manifiesto(d / "application.fam", "Momentum")
    assert (a.appid, a.nombre, a.categoria, a.fuente) == ("mi_app", "Mi App", "Tools", "Momentum")
    (d / "application.fam").write_text("App(\n    appid='otra',\n    name='Otra',\n    apptype=FlipperAppType.MENUEXTERNAL,\n)\n")
    a = c.leer_manifiesto(d / "application.fam", "X")
    assert (a.appid, a.nombre, a.categoria) == ("otra", "Otra", "")


def test_manifiesto_no_externo_se_ignora(tmp_path):
    d = app(tmp_path, "s", "servicio", "Servicio", tipo="SERVICE")
    assert c.leer_manifiesto(d / "application.fam", "X") is None
    assert c.apps_en(tmp_path, "X") == []


def test_normalizar_nombre():
    assert c.normalizar_nombre("[ESP32] WiFi Marauder v1.2") == c.normalizar_nombre("ESP32 WiFi-Marauder")
    assert c.normalizar_nombre("Dice [RM]") == c.normalizar_nombre("dice")
    assert c.normalizar_nombre("NRF24 Scanner") != c.normalizar_nombre("Scanner")


def test_es_juego():
    j = c.App("a", "A", "Games", Path("."), "X")
    g = c.App("b", "B", "GPIO/Games", Path("."), "X")
    t = c.App("c", "C", "Tools", Path("."), "X")
    assert c.es_juego(j) and c.es_juego(g) and not c.es_juego(t)


def test_huella_vacia_nunca_es_repetida(tmp_path):
    a = app(tmp_path, "a", "a", "A", codigo="")
    b = app(tmp_path, "b", "b", "B", codigo="")
    assert c.parecido(c.huella(a), c.huella(b)) == 0.0


def test_elegir_nuevas(tmp_path):
    base_dir, m, u = tmp_path / "rm", tmp_path / "m", tmp_path / "u"
    app(base_dir, "marauder", "wifi_marauder", "WiFi Marauder", codigo="int marauder_base(void) { return 1234567; }\n" * 3)
    app(base_dir, "copia_base", "base_copia", "Algo Base")
    base = c.apps_en(base_dir, "RogueMaster")

    app(m, "m1", "wifi_marauder", "Otro nombre", codigo="")                     # mismo appid
    app(m, "m2", "esp32_wifi_marauder", "[ESP32] WiFi Marauder", codigo="")     # mismo nombre
    app(m, "m3", "renombrada", "Nombre Distinto")                              # mismo código
    mitad = "\n".join(CODIGO.splitlines()[:30]) + "\n" + "\n".join(
        f"    float otra_cosa_{i} = medir({i});" for i in range(30))
    app(m, "m4", "parecida", "Parecida", codigo=mitad)                         # 50 % -> parecida
    app(m, "m5", "juego", "Juego", categoria="Games", codigo="int g = 99999999;\n")
    app(m, "m6", "nrf_jammer", "Jammer", codigo="int j = 88888888;\n")
    app(m, "m7", "nueva", "Sub-GHz Editor", codigo="int editor_unico(void){return 777777;}\n")
    app(u, "u1", "nueva_unl", "Sub GHz Editor", codigo="")                     # repetida de m7
    cand = c.apps_en(m, "Momentum") + c.apps_en(u, "Unleashed")

    sel = c.elegir_nuevas(base, cand, prohibida=lambda a: "jammer" in a.appid)
    assert [a.appid for a in sel.nuevas] == ["parecida", "nueva"]
    rep = {a.appid: motivo for a, motivo in sel.repetidas}
    assert set(rep) == {"wifi_marauder", "esp32_wifi_marauder", "renombrada", "nueva_unl"}
    assert "RogueMaster" in rep["renombrada"] and "Momentum" in rep["nueva_unl"]
    assert [a.appid for a, _ in sel.parecidas] == ["parecida"]
    assert [a.appid for a in sel.juegos] == ["juego"]
    assert [a.appid for a in sel.prohibidas] == ["nrf_jammer"]


def test_juegos_a_quitar_e_informe(tmp_path):
    app(tmp_path, "snake", "snake", "Snake Game", categoria="Games", codigo="")
    app(tmp_path, "doom", "doom", "DOOM", categoria="Games", codigo="")
    app(tmp_path, "tool", "tool", "Tool", codigo="")
    base = c.apps_en(tmp_path, "RogueMaster")
    quitar = c.juegos_a_quitar(base, {"snake", "tetris"})
    assert [a.appid for a in quitar] == ["doom"]
    assert c.basicos_faltantes(base, {"snake", "tetris"}) == ["tetris"]

    sel = c.Seleccion()
    md = c.informe_md(sel, quitar, ["tetris"], ["rota"])
    assert "DOOM" in md and "tetris" in md and "rota" in md


def test_estado_e_informe_ida_y_vuelta(tmp_path):
    a = c.App("nueva", "Sub-GHz Editor", "Sub-GHz", tmp_path / "x", "Unleashed")
    r = c.App("dup", "Dup", "Tools", tmp_path / "y", "Momentum")
    sel = c.Seleccion(nuevas=[a], repetidas=[(r, "mismo appid")], parecidas=[(a, "'Otra', 50%")])
    j = c.App("doom", "DOOM", "Games", tmp_path / "z", "RogueMaster")
    c.guardar_estado(tmp_path, sel, [j], [])
    (tmp_path / c.FALLIDAS).write_text("rota\n")
    md = c.informe_desde_estado(tmp_path)
    assert "Sub-GHz Editor" in md and "'Otra', 50%" in md and "mismo appid" in md
    assert "DOOM" in md and "`rota`" in md and "no compilaron: **1**" in md
    assert c.main(["informe", str(tmp_path)]) == 0


def test_manifiesto_catalogo_oficial():
    con_subdir = (
        "sourcecode:\n  type: git\n  location:\n"
        "    origin: https://github.com/xMasterX/all-the-plugins.git\n"
        "    commit_sha: a2004a3539c50ced20f6f24e61ba17c1dd86460b\n"
        "    subdir: apps_source_code/t5577_multiwriter\n"
        'description: "@./catalog/docs/Readme.md"\n')
    assert c.leer_manifiesto_catalogo(con_subdir) == (
        "https://github.com/xMasterX/all-the-plugins.git",
        "a2004a3539c50ced20f6f24e61ba17c1dd86460b", "apps_source_code/t5577_multiwriter")
    sin = ("sourcecode:\n  type: git\n  location:\n    origin: 'https://github.com/a/b'\n"
           "    commit_sha: \"abc123\"\n")
    assert c.leer_manifiesto_catalogo(sin) == ("https://github.com/a/b", "abc123", "")
    assert c.leer_manifiesto_catalogo("description: x\n") is None


def test_pendientes_catalogo_salta_juegos_y_ids_conocidos(tmp_path):
    for cat, appid in (("Tools", "nueva"), ("Tools", "ya_esta"), ("Games", "juego"), ("NFC", "otra")):
        d = tmp_path / "applications" / cat / appid
        d.mkdir(parents=True)
        (d / "manifest.yml").write_text(
            f"sourcecode:\n  location:\n    origin: https://x/{appid}\n    commit_sha: s{appid}\n")
    (tmp_path / "applications" / "NFC" / "otra" / "manifest.yml").write_text("description: rota\n")
    pend = c.pendientes_catalogo(tmp_path, {"ya_esta"})
    assert pend == [("nueva", "Tools", "https://x/nueva", "snueva", "")]
