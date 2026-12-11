#!/bin/bash
# Prueba a compilar cada app traída de otro firmware (lista .delfinos_added_apps.txt que
# deja aplicar_delfinos.py). Cada una se prueba SOLA: primero se apartan todas las
# traídas y se devuelven de a una, porque una app rota (por ejemplo, con una librería
# vacía) hace fallar a fbt para cualquier app del árbol. La que compila se queda; la que
# no, sale del árbol (el paquete no falla) y queda anotada en el informe.
# Uso: firmware/probar_cosecha.sh <carpeta del firmware> <archivo de informe>
set -uo pipefail

FW="${1:?carpeta del firmware}"
INFORME="${2:?ruta del informe .md}"
AQUI="$(cd "$(dirname "$0")" && pwd)"
LISTA="$FW/.delfinos_added_apps.txt"
FALLIDAS="$FW/.delfinos_fallidas.txt"
EXT="$FW/applications/external"
ESPERA="$(mktemp -d)"
: > "$FALLIDAS"

ok=0; ko=0
if [ -s "$LISTA" ]; then
  # 1) apartar todas las traídas
  while IFS='|' read -r CARPETA APPID; do
    [ -n "$CARPETA" ] && [ -d "$EXT/$CARPETA" ] && mv "$EXT/$CARPETA" "$ESPERA/"
  done < "$LISTA"
  # 2) devolver y probar de a una
  echo "=== Probando una por una las apps traídas de otros firmwares ==="
  while IFS='|' read -r CARPETA APPID; do
    [ -z "$CARPETA" ] && continue
    [ -z "$APPID" ] && APPID="$CARPETA"
    [ -d "$ESPERA/$CARPETA" ] || continue
    mv "$ESPERA/$CARPETA" "$EXT/"
    if (cd "$FW" && ./fbt "fap_$APPID") > "/tmp/fap_$APPID.log" 2>&1; then
      echo "   OK    $CARPETA"; ok=$((ok+1))
    else
      echo "   FALLA $CARPETA -> no va en el paquete"
      grep -E "error|\*\*\*" "/tmp/fap_$APPID.log" | head -n 4 || true
      rm -rf "${EXT:?}/$CARPETA"
      echo "$CARPETA ($APPID)" >> "$FALLIDAS"
      ko=$((ko+1))
    fi
  done < "$LISTA"
fi
rm -rf "$ESPERA"
echo "=== Apps traídas: $ok compilan, $ko no compilan ==="

python3 "$AQUI/cosecha.py" informe "$FW" > "$INFORME"
echo "Informe: $INFORME"
