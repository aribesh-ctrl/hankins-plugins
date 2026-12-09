#!/usr/bin/env bash
# Pasa pluginval a todos los VST3 de la coleccion, del nivel 1 al 10, sin desactivar pruebas.
# Uso: audit/run_pluginval.sh [ruta_pluginval] [carpeta_build]
# En Mac: descarga pluginval de https://github.com/Tracktion/pluginval/releases y pasa la ruta.
set -u
PV="${1:-/home/claude/tools/pluginval/pluginval}"
BUILD="${2:-$(dirname "$0")/../build}"
OUT="$(dirname "$0")/logs/pluginval"; mkdir -p "$OUT"
PLUGINS=("Altitud Maxima L" "Brisa DS" "Cabina C" "Canal Hankins CH" "Carga Pesada FT" "Chispa XC" "Cleaner CL" "Diapason TU"
         "Eco Charlie DL" "Hangar RB" "Controlador VX" "Niebla NR" "Pista Libre GT" "Sonrisa RS" "Karman CP" "Low Pass BX"
         "Flight EQ" "Torre de Control MT" "Turbulencia Cero DY")
printf "%-22s" "plugin"; for l in $(seq 1 10); do printf "%4s" "$l"; done; echo
for p in "${PLUGINS[@]}"; do
  path=$(find "$BUILD" -path "*Release/VST3/$p.vst3" -maxdepth 4 | head -1)
  printf "%-22s" "$p"
  if [ -z "$path" ]; then echo "  (no compilado)"; continue; fi
  for l in $(seq 1 10); do
    log="$OUT/${p// /_}_nivel$l.log"
    if "$PV" --strictness-level "$l" --validate-in-process --timeout-ms 600000 --output-dir "$OUT" --validate "$path" > "$log" 2>&1; then printf "%4s" "ok"; else printf "%4s" "XX"; fi
  done; echo
done
