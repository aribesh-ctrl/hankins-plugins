#!/bin/bash
# ============================================================================
#  Borra del Mac todos los plugins de Hankins Studio (cualquier version y nombre)
#  Lo usan el instalador (antes de instalar) y el desinstalador.
#  Uso: hs_borrar_plugins.sh [--presets]   (con --presets borra tambien presets y ajustes)
#  Se ejecuta como root desde el .pkg; tambien vale con sudo desde Terminal.
# ============================================================================
set -u
LOG="/Library/Logs/Hankins Studio Desinstalacion.log"
echo "=== $(date) · $0 $*" >> "$LOG" 2>/dev/null || LOG=/dev/null

# Usuario que tiene la sesion abierta (el .pkg corre como root)
CU=$(stat -f%Su /dev/console 2>/dev/null || echo "$USER")
UHOME=$(dscl . -read "/Users/$CU" NFSHomeDirectory 2>/dev/null | awk '{print $2}')
[ -z "$UHOME" ] && UHOME="/Users/$CU"

# Nombres que han tenido los plugins (por si un paquete antiguo no lleva el identificador)
NAMES=("Vuelo EQ" "Flight EQ" "The EQ" "Pulso EQ"
       "Vuelo Raso BX" "Low Pass BX" "Low Pass" "The Bass" "Below Zero" "Below Zero SB" "The Sub"
       "Axial Compressor" "Cabina C"
       "Caja Negra" "Torre de Control MT"
       "Roger Vocal" "Controlador VX" "Locutor VX"
       "Brissa" "Brisa DS"
       "Loud and Clear" "Cavok" "Cleaner CL"
       "Damper Resonances" "Turbulencia Cero DY"
       "Tuning" "Diapason TU"
       "Karman CP" "Techo CP"
       "Altitud Maxima L" "Niebla NR" "Hangar RB" "Eco Charlie DL" "Carga Pesada FT" "Chispa XC"
       "Sonrisa RS" "Pista Libre GT" "Canal Hankins CH")

FOLDERS=("/Library/Audio/Plug-Ins/Components" "/Library/Audio/Plug-Ins/VST3" "/Library/Audio/Plug-Ins/VST"
         "/Library/Application Support/Avid/Audio/Plug-Ins"
         "$UHOME/Library/Audio/Plug-Ins/Components" "$UHOME/Library/Audio/Plug-Ins/VST3" "$UHOME/Library/Audio/Plug-Ins/VST")

borrar() { echo "borrado: $1" >> "$LOG"; rm -rf "$1"; }

for dir in "${FOLDERS[@]}"; do
  [ -d "$dir" ] || continue
  for b in "$dir"/*.component "$dir"/*.vst3 "$dir"/*.vst "$dir"/*.aaxplugin; do
    [ -e "$b" ] || continue
    id=$(/usr/libexec/PlistBuddy -c "Print :CFBundleIdentifier" "$b/Contents/Info.plist" 2>/dev/null || true)
    case "$id" in com.hankinsstudio.*) borrar "$b"; continue ;; esac
    base=$(basename "$b"); base="${base%.*}"
    # Por nombre solo si ademas lleva la marca de Hankins dentro (fabricante Hnks o "Hankins"):
    # hay nombres genericos ("Tuning", "Low Pass", "The EQ"...) que podria usar otra marca
    for n in "${NAMES[@]}"; do
      if [ "$base" = "$n" ]; then
        if grep -qiE "hankins|Hnks" "$b/Contents/Info.plist" 2>/dev/null; then borrar "$b"; else echo "respetado (otra marca): $b" >> "$LOG"; fi
        break
      fi
    done
  done
done

# Recibos del instalador: macOS deja de creer que la coleccion esta instalada
for r in $(pkgutil --pkgs 2>/dev/null | grep '^com\.hankinsstudio\.'); do
  pkgutil --forget "$r" >> "$LOG" 2>&1
done

# Cache de Audio Units: Logic y GarageBand vuelven a leer la lista
killall -9 AudioComponentRegistrar >/dev/null 2>&1 || true
rm -f "$UHOME/Library/Caches/AudioUnitCache/com.apple.audiounits.cache" 2>/dev/null || true

if [ "${1:-}" = "--presets" ]; then
  borrar "$UHOME/Library/Audio/Presets/Hankins Studio"
  borrar "$UHOME/Library/Application Support/Hankins Studio"
fi
echo "hecho" >> "$LOG"
exit 0
