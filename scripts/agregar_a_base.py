#!/usr/bin/env python3
"""Suma a la base de DelfinOS (mandos_extra/infrared) los mandos de otras fuentes que
traen codigos que la base todavia no tiene.

Uso:  python3 agregar_a_base.py <base> <fuente> [<fuente> ...] [--copia <carpeta>]
  base:    mandos_extra/infrared (se le AGREGAN archivos; nunca se borra ni pisa nada)
  fuente:  carpetas <Categoria>/<Marca>/...*.ir (clon de Flipper-IRDB, lo convertido por
           fuentes_ir.py...). Categorias en ingles pasan al espanol.
  --copia: ademas deja SOLO lo agregado, con la misma estructura, en esa carpeta
           (para copiarlo encima de la SD sin tocar lo que ya hay).

Reglas:
- Un mando entra si trae al menos UN codigo que no esta en ninguna parte de la base
  (protocolo+direccion+comando, o la captura cruda). Entra completo, para que sirva
  como mando. Si todos sus codigos ya estaban, no entra.
- Va a <Categoria>/<Marca>/ usando la carpeta de marca que ya exista ("SAMSUNG" y
  "Samsung" son la misma). En Varios_por_marca se respeta la letra: Varios_por_marca/S/Sony/.
- Si ya hay un archivo con ese nombre, se agrega con sufijo (_2, _3...).
"""
import shutil
import sys
from pathlib import Path

AQUI = Path(__file__).resolve().parent
sys.path.insert(0, str(AQUI))
import base_universal as bu  # noqa: E402


def claves(texto):
    out = set()
    for s in bu.leer_ir(texto):
        k = bu.clave_parsed(s) or bu.clave_raw(s)
        if k:
            out.add(k)
    return out


def _letra(marca):
    c = marca[:1].upper()
    return c if c.isalpha() else "0-9"


def _carpetas_de_marca(base):
    """{(categoria, clave_marca): ruta relativa de la carpeta de marca existente}"""
    mapa = {}
    for d in sorted(p for p in base.rglob("*") if p.is_dir()):
        rel = d.relative_to(base).parts
        cm = bu.categoria_y_marca(rel + ("x.ir",))
        if cm and cm[1] == rel[-1]:
            mapa.setdefault((cm[0], bu.clave_marca(cm[1])), Path(*rel))
    return mapa


def destino_de(base_mapa, categoria, marca, rel):
    if marca == "Varios" and len(rel) == 2:  # archivo suelto en la categoria
        return Path(categoria)
    existente = base_mapa.get((categoria, bu.clave_marca(marca)))
    if existente:
        return existente
    if categoria == "Varios_por_marca":
        return Path(categoria) / _letra(marca) / marca
    return Path(categoria) / marca


def _libre(ruta):
    if not ruta.exists():
        return ruta
    for n in range(2, 1000):
        r = ruta.with_name(f"{ruta.stem}_{n}{ruta.suffix}")
        if not r.exists():
            return r
    raise RuntimeError(f"demasiados archivos con el nombre {ruta}")


def agregar(base, fuentes, copia=None):
    base = Path(base)
    vistos = set()
    for ir in base.rglob("*.ir"):
        vistos |= claves(ir.read_text(encoding="utf-8", errors="ignore"))
    mapa = _carpetas_de_marca(base)
    resumen = {"agregados": 0, "repetidos": 0, "codigos_nuevos": 0}
    for fuente in map(Path, fuentes):
        for ir in sorted(fuente.rglob("*.ir")):
            rel = ir.relative_to(fuente).parts
            cm = bu.categoria_y_marca(rel)
            if not cm:
                continue
            texto = ir.read_text(encoding="utf-8", errors="ignore")
            nuevas = claves(texto) - vistos
            if not nuevas:
                resumen["repetidos"] += 1
                continue
            carpeta = destino_de(mapa, cm[0], cm[1], rel)
            mapa.setdefault((cm[0], bu.clave_marca(cm[1])), carpeta)
            dst = _libre(base / carpeta / ir.name)
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(ir, dst)
            if copia:
                c = Path(copia) / dst.relative_to(base)
                c.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(ir, c)
            vistos |= nuevas
            resumen["agregados"] += 1
            resumen["codigos_nuevos"] += len(nuevas)
    return resumen


def main(argv):
    copia = None
    if "--copia" in argv:
        i = argv.index("--copia")
        copia = argv[i + 1]
        argv = argv[:i] + argv[i + 2:]
    if len(argv) < 2:
        print(__doc__)
        return 1
    r = agregar(argv[0], argv[1:], copia)
    print(f"Agregados {r['agregados']} mandos con {r['codigos_nuevos']} codigos nuevos "
          f"({r['repetidos']} mandos ya estaban completos en la base y no se agregaron)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
