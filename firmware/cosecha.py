"""Cosecha de apps para DelfínOS: decide qué apps de otros firmwares entran sin repetir.

Una "app" es una carpeta con application.fam (como la busca fbt: un nivel bajo
applications/external). Se juzga por su primera App(...) de tipo EXTERNAL o
MENUEXTERNAL.

Una candidata es REPETIDA si coincide con una app que ya está (la base o una
candidata anterior, en orden de prioridad) por:
  1. el appid,
  2. el nombre visible normalizado, o
  3. el código: líneas de .c/.h compartidas / máximo de líneas de las dos >= UMBRAL_REPETIDA.
Si el parecido de código queda entre UMBRAL_PARECIDA y UMBRAL_REPETIDA, entra igual
pero se anota como "parecida" en el informe.
"""
from __future__ import annotations

import json
import re
import sys
import unicodedata
import zlib
from dataclasses import dataclass, field
from pathlib import Path
from typing import Callable

UMBRAL_REPETIDA = 0.75
UMBRAL_PARECIDA = 0.40
TIPOS_EXTERNOS = ("EXTERNAL", "MENUEXTERNAL")


@dataclass(frozen=True)
class App:
    appid: str
    nombre: str
    categoria: str
    carpeta: Path
    fuente: str


@dataclass
class Seleccion:
    nuevas: list = field(default_factory=list)       # [App]
    repetidas: list = field(default_factory=list)    # [(App, motivo)]
    parecidas: list = field(default_factory=list)    # [(App, a quién se parece)]
    juegos: list = field(default_factory=list)       # [App]
    prohibidas: list = field(default_factory=list)   # [App]


def _campo(bloque: str, clave: str) -> str:
    m = re.search(clave + r"""\s*=\s*["']([^"']*)["']""", bloque)
    return m.group(1) if m else ""


def leer_manifiesto(fam: Path, fuente: str) -> App | None:
    try:
        texto = fam.read_text(encoding="utf-8", errors="ignore")
    except OSError:
        return None
    for bloque in re.split(r"\bApp\s*\(", texto)[1:]:
        tipo = re.search(r"apptype\s*=\s*FlipperAppType\.(\w+)", bloque)
        if not tipo or tipo.group(1) not in TIPOS_EXTERNOS:
            continue
        appid = _campo(bloque, "appid")
        if appid:
            return App(appid, _campo(bloque, "name") or appid, _campo(bloque, "fap_category"),
                       fam.parent, fuente)
    return None


def apps_en(raiz: Path, fuente: str) -> list[App]:
    """Apps en raiz/<carpeta>/application.fam (un nivel, como fbt)."""
    salida = []
    for fam in sorted(Path(raiz).glob("*/application.fam")):
        a = leer_manifiesto(fam, fuente)
        if a:
            salida.append(a)
    return salida


_ETIQUETAS = re.compile(r"\[(rm|mntm|unl|xfw|ofw|old|new)\]|\((rm|old|new|original|improved)\)")


def normalizar_nombre(nombre: str) -> str:
    n = unicodedata.normalize("NFKD", nombre).encode("ascii", "ignore").decode().lower()
    n = _ETIQUETAS.sub("", n)
    n = re.sub(r"\bv?\d+(\.\d+)+\b", "", n)  # versiones (v1.2, 0.3.1)
    return re.sub(r"[^a-z0-9]", "", n)


def _claves_nombre(nombre: str) -> set[str]:
    """Nombre normalizado, y también sin el prefijo entre corchetes ([ESP32] WiFi
    Marauder == WiFi Marauder) si lo que queda es lo bastante largo para no confundir."""
    claves = {normalizar_nombre(nombre)}
    sin = normalizar_nombre(re.sub(r"\[[^\]]*\]", "", nombre))
    if len(sin) >= 8:
        claves.add(sin)
    return {k for k in claves if k}


def es_juego(app: App) -> bool:
    cat = app.categoria.lower()
    return cat == "games" or cat.endswith("/games") or cat.startswith("games/")


def huella(carpeta: Path) -> frozenset:
    lineas = set()
    for f in Path(carpeta).rglob("*"):
        if f.suffix not in (".c", ".h") or not f.is_file():
            continue
        for linea in f.read_text(encoding="utf-8", errors="ignore").splitlines():
            linea = re.sub(r"\s+", "", linea)
            if len(linea) > 12 and not linea.startswith(("//", "#include", "/*", "*")):
                lineas.add(zlib.crc32(linea.encode()))
    return frozenset(lineas)


def parecido(a: frozenset, b: frozenset) -> float:
    if not a or not b:
        return 0.0
    return len(a & b) / max(len(a), len(b))


def elegir_nuevas(base: list[App], candidatas: list[App],
                  prohibida: Callable[[App], bool]) -> Seleccion:
    sel = Seleccion()
    ids = {a.appid.lower(): a for a in base}
    nombres = {}
    for a in base:
        for k in _claves_nombre(a.nombre):
            nombres.setdefault(k, a)
    huellas = {}  # carpeta -> (App, huella), calculadas al necesitarlas

    def huellas_de(pool):
        for a in pool:
            if a.carpeta not in huellas:
                huellas[a.carpeta] = (a, huella(a.carpeta))
        return huellas.values()

    pool = list(base)
    for cand in candidatas:
        if es_juego(cand):
            sel.juegos.append(cand)
            continue
        if prohibida(cand):
            sel.prohibidas.append(cand)
            continue
        if cand.appid.lower() in ids:
            otra = ids[cand.appid.lower()]
            sel.repetidas.append((cand, f"mismo appid que '{otra.nombre}' ({otra.fuente})"))
            continue
        iguales = [nombres[k] for k in _claves_nombre(cand.nombre) if k in nombres]
        if iguales:
            otra = iguales[0]
            sel.repetidas.append((cand, f"mismo nombre que '{otra.nombre}' ({otra.fuente})"))
            continue
        h = huella(cand.carpeta)
        mejor, valor = None, 0.0
        for otra, h_otra in huellas_de(pool):
            p = parecido(h, h_otra)
            if p > valor:
                mejor, valor = otra, p
        if mejor and valor >= UMBRAL_REPETIDA:
            sel.repetidas.append(
                (cand, f"mismo código ({valor:.0%}) que '{mejor.nombre}' ({mejor.fuente})"))
            continue
        if mejor and valor >= UMBRAL_PARECIDA:
            sel.parecidas.append((cand, f"'{mejor.nombre}' ({mejor.fuente}), {valor:.0%}"))
        sel.nuevas.append(cand)
        pool.append(cand)
        huellas[cand.carpeta] = (cand, h)
        ids[cand.appid.lower()] = cand
        for k in _claves_nombre(cand.nombre):
            nombres.setdefault(k, cand)
    return sel


def juegos_a_quitar(base: list[App], basicos: set[str]) -> list[App]:
    return [a for a in base if es_juego(a) and a.appid not in basicos]


def basicos_faltantes(base: list[App], basicos: set[str]) -> list[str]:
    presentes = {a.appid for a in base}
    return sorted(b for b in basicos if b not in presentes)


def leer_lista(ruta: Path) -> set[str]:
    return {l.strip() for l in Path(ruta).read_text(encoding="utf-8").splitlines()
            if l.strip() and not l.lstrip().startswith("#")}


def leer_manifiesto_catalogo(texto: str):
    """manifest.yml del catálogo oficial de Flipper -> (origin, commit_sha, subdir) o None."""
    def valor(clave):
        m = re.search(r"^\s*" + clave + r"""\s*:\s*["']?([^"'\s#]+)""", texto, re.M)
        return m.group(1) if m else ""
    origin, sha = valor("origin"), valor("commit_sha")
    if not origin or not sha:
        return None
    return origin, sha, valor("subdir")


def pendientes_catalogo(catalogo: Path, ids_conocidos: set[str]) -> list:
    """Apps del catálogo oficial (applications/<categoría>/<appid>/manifest.yml) que no son
    juegos y cuyo appid todavía no está. Devuelve [(appid, categoría, origin, sha, subdir)]."""
    conocidos = {i.lower() for i in ids_conocidos}
    salida = []
    for man in sorted(Path(catalogo).glob("applications/*/*/manifest.yml")):
        appid, categoria = man.parent.name, man.parent.parent.name
        if categoria.lower() == "games" or appid.lower() in conocidos:
            continue
        datos = leer_manifiesto_catalogo(man.read_text(encoding="utf-8", errors="ignore"))
        if datos:
            salida.append((appid, categoria, *datos))
    return salida


ESTADO = ".delfinos_cosecha.json"
FALLIDAS = ".delfinos_fallidas.txt"


def _a_dict(a: App) -> dict:
    return {"appid": a.appid, "nombre": a.nombre, "categoria": a.categoria,
            "carpeta": str(a.carpeta), "fuente": a.fuente}


def _de_dict(d: dict) -> App:
    return App(d["appid"], d["nombre"], d["categoria"], Path(d["carpeta"]), d["fuente"])


def guardar_estado(fw: Path, sel: Seleccion, juegos_quitados: list[App],
                   faltan_basicos: list[str]) -> None:
    """Guarda lo decidido en <fw>/.delfinos_cosecha.json para armar el informe
    después de probar la compilación (probar_cosecha.sh)."""
    datos = {
        "nuevas": [_a_dict(a) for a in sel.nuevas],
        "repetidas": [[_a_dict(a), m] for a, m in sel.repetidas],
        "parecidas": [[_a_dict(a), m] for a, m in sel.parecidas],
        "juegos": [_a_dict(a) for a in sel.juegos],
        "prohibidas": [_a_dict(a) for a in sel.prohibidas],
        "juegos_quitados": [_a_dict(a) for a in juegos_quitados],
        "faltan_basicos": faltan_basicos,
    }
    (Path(fw) / ESTADO).write_text(json.dumps(datos, ensure_ascii=False, indent=1), encoding="utf-8")


def informe_desde_estado(fw: Path) -> str:
    fw = Path(fw)
    ruta = fw / ESTADO
    d = json.loads(ruta.read_text(encoding="utf-8")) if ruta.exists() else {}
    sel = Seleccion(
        nuevas=[_de_dict(x) for x in d.get("nuevas", [])],
        repetidas=[(_de_dict(x), m) for x, m in d.get("repetidas", [])],
        parecidas=[(_de_dict(x), m) for x, m in d.get("parecidas", [])],
        juegos=[_de_dict(x) for x in d.get("juegos", [])],
        prohibidas=[_de_dict(x) for x in d.get("prohibidas", [])],
    )
    fallidas = []
    if (fw / FALLIDAS).exists():
        fallidas = [l.strip() for l in (fw / FALLIDAS).read_text(encoding="utf-8").splitlines() if l.strip()]
    return informe_md(sel, [_de_dict(x) for x in d.get("juegos_quitados", [])],
                      d.get("faltan_basicos", []), fallidas)


def informe_md(sel: Seleccion, juegos_quitados: list[App], faltan_basicos: list[str],
               fallidas: list[str]) -> str:
    def fila(a: App, extra: str = "") -> str:
        return f"| {a.nombre} | `{a.appid}` | {a.categoria or '-'} | {a.fuente} | {extra} |"

    cab = "| App | appid | Categoría | Fuente | Detalle |\n|---|---|---|---|---|"
    partes = [
        "# Informe de apps de DelfínOS",
        "",
        f"- Apps nuevas traídas de otros firmwares: **{len(sel.nuevas)}**",
        f"- Descartadas por repetidas: **{len(sel.repetidas)}**",
        f"- Juegos de otros firmwares no incluidos: **{len(sel.juegos)}**",
        f"- Juegos de RogueMaster quitados (solo quedan los básicos): **{len(juegos_quitados)}**",
        f"- Prohibidas (jammers / BLE spam / fuerza bruta): **{len(sel.prohibidas)}**",
        f"- Nuevas que no compilaron: **{len(fallidas)}**",
        "",
        "## Apps nuevas", "", cab,
        *[fila(a, next((d for p, d in sel.parecidas if p == a), "")) for a in sel.nuevas],
        "",
        "## No compilaron sobre RogueMaster (no van en el paquete)", "",
        *([f"- `{x}`" for x in fallidas] or ["- ninguna"]),
        "",
        "## Repetidas (ya estaban)", "", cab,
        *[fila(a, motivo) for a, motivo in sel.repetidas],
        "",
        "## Juegos quitados de la base", "",
        ", ".join(sorted(a.nombre for a in juegos_quitados)) or "ninguno",
        "",
    ]
    if faltan_basicos:
        partes += ["## Aviso: juegos básicos que no están en la base", "",
                   ", ".join(f"`{b}`" for b in faltan_basicos), ""]
    partes += ["## Prohibidas", "", ", ".join(f"`{a.appid}`" for a in sel.prohibidas) or "ninguna", ""]
    return "\n".join(partes)


def main(argv: list[str]) -> int:
    """Uso: python3 cosecha.py informe <carpeta del firmware>  -> imprime el informe."""
    if len(argv) == 2 and argv[0] == "informe":
        print(informe_desde_estado(Path(argv[1])))
        return 0
    print(main.__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
