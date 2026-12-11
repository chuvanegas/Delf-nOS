#!/bin/bash
# Prueba a compilar cada app traída de otro firmware (lista .delfinos_added_apps.txt que
# deja aplicar_delfinos.py). La que no compila contra RogueMaster se saca del árbol para
# que el paquete no falle, y queda anotada en informe_apps.md ("No compilaron").
# Uso: firmware/probar_cosecha.sh <carpeta del firmware> <archivo de informe>
set -uo pipefail

FW="${1:?carpeta del firmware}"
INFORME="${2:?ruta del informe .md}"
AQUI="$(cd "$(dirname "$0")" && pwd)"
LISTA="$FW/.delfinos_added_apps.txt"
FALLIDAS="$FW/.delfinos_fallidas.txt"
: > "$FALLIDAS"

ok=0; ko=0
if [ -s "$LISTA" ]; then
  echo "=== Probando apps traídas de otros firmwares ==="
  while IFS='|' read -r CARPETA APPID; do
    [ -z "$CARPETA" ] && continue
    [ -z "$APPID" ] && APPID="$CARPETA"
    if (cd "$FW" && ./fbt "fap_$APPID") > "/tmp/fap_$APPID.log" 2>&1; then
      echo "   OK    $CARPETA"; ok=$((ok+1))
    else
      echo "   FALLA $CARPETA -> no va en el paquete"
      tail -n 8 "/tmp/fap_$APPID.log" || true
      rm -rf "$FW/applications/external/$CARPETA"
      echo "$CARPETA ($APPID)" >> "$FALLIDAS"
      ko=$((ko+1))
    fi
  done < "$LISTA"
fi
echo "=== Apps traídas: $ok compilan, $ko no compilan ==="

python3 "$AQUI/cosecha.py" informe "$FW" > "$INFORME"
echo "Informe: $INFORME"
