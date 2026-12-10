#!/bin/bash
# ============================================================================
#  Crea el INSTALADOR y el DESINSTALADOR de la coleccion Hankins Studio (Mac)
#
#  Uso (en Terminal, desde la carpeta del proyecto):
#      ./scripts/build_mac_installer.sh            (version del proyecto)
#      ./scripts/build_mac_installer.sh 0.14.0     (otra version)
#
#  Necesita: Xcode, CMake y Ninja  (brew install cmake ninja)
#  Resultado, en dist/:
#      Hankins Studio Collection <version>.pkg     instala (y antes borra cualquier version anterior)
#      Desinstalar Hankins Studio.pkg              deja el Mac sin rastro de la coleccion
#      desinstalar.command                         lo mismo, desde Terminal (doble clic)
# ============================================================================
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DEFAULT_VERSION=$(sed -n 's/^project(HankinsCollection VERSION \([0-9.]*\).*/\1/p' "$ROOT/CMakeLists.txt")
VERSION="${1:-$DEFAULT_VERSION}"
BUILD="$ROOT/build-release"
STAGE="$BUILD/pkg-stage"
DIST="$ROOT/dist"
PKGS="$BUILD/pkgs"
# objetivo de CMake : nombre del plugin (el del archivo .component / .vst3)
PLUGINS=("TheEQ:Vuelo EQ" "TheBass:Vuelo Raso BX" "Cabina:Axial Compressor" "Torre:Caja Negra"
         "Altitud:Altitud Maxima L" "Locutor:Roger Vocal" "Niebla:Niebla NR" "Brisa:Brissa"
         "Techo:Karman CP" "Cleaner:Loud and Clear" "Hangar:Hangar RB" "Eco:Eco Charlie DL"
         "Carga:Carga Pesada FT" "Chispa:Chispa XC" "Diapason:Tuning" "Sonrisa:Sonrisa RS"
         "Turbulencia:Damper Resonances" "Pista:Pista Libre GT" "Canal:Canal Hankins CH")

# HS_ONLY="TheEQ Cabina ..." compila solo esos (para repartir en varios Macs);
# HS_SKIP_BUILD=1 empaqueta lo que ya este compilado en build-release.
if [ -z "${HS_SKIP_BUILD:-}" ]; then
    echo "==> Compilando la coleccion $VERSION (universal: Apple Silicon + Intel)..."
    cmake -S "$ROOT" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release \
          -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 -DHS_BUILD_TESTS=OFF
    targets=()
    for entry in "${PLUGINS[@]}"; do
        t="${entry%%:*}"
        if [ -n "${HS_ONLY:-}" ] && [[ " $HS_ONLY " != *" $t "* ]]; then continue; fi
        targets+=("${t}_AU" "${t}_VST3")
    done
    cmake --build "$BUILD" --config Release --target "${targets[@]}"
    [ -n "${HS_ONLY:-}" ] && { echo "==> Compilados: $HS_ONLY"; exit 0; }
fi

echo "==> Preparando los archivos..."
rm -rf "$STAGE" "$PKGS"
mkdir -p "$STAGE/AU" "$STAGE/VST3" "$STAGE/AAX" "$PKGS" "$DIST"
for entry in "${PLUGINS[@]}"; do
    target="${entry%%:*}"; product="${entry#*:}"
    art="$BUILD/${target}_artefacts/Release"
    cp -R "$art/AU/$product.component" "$STAGE/AU/"
    cp -R "$art/VST3/$product.vst3"    "$STAGE/VST3/"
    [ -d "$art/AAX/$product.aaxplugin" ] && cp -R "$art/AAX/$product.aaxplugin" "$STAGE/AAX/" || true
done
# Firma "ad hoc" (local): basta para usar los plugins en este Mac. Para otros Macs: Developer ID + notarizacion.
for bundle in "$STAGE"/AU/* "$STAGE"/VST3/*; do codesign --force --deep --sign - "$bundle"; done

# --- scripts de los paquetes ---------------------------------------------------
SCR_PRE="$BUILD/scripts-limpieza";   mkdir -p "$SCR_PRE"
SCR_POST="$BUILD/scripts-registro";  mkdir -p "$SCR_POST"
SCR_UNP="$BUILD/scripts-desinstalar"; mkdir -p "$SCR_UNP"
SCR_UNA="$BUILD/scripts-borrar-ajustes"; mkdir -p "$SCR_UNA"
for d in "$SCR_PRE" "$SCR_UNP" "$SCR_UNA"; do cp "$ROOT/scripts/pkg/hs_borrar_plugins.sh" "$d/"; done

# Antes de instalar: fuera cualquier version anterior (tambien las de nombre antiguo)
cat > "$SCR_PRE/preinstall" <<'EOS'
#!/bin/bash
"$(dirname "$0")/hs_borrar_plugins.sh"
exit 0
EOS
# Despues de instalar: que Logic vuelva a leer los Audio Units
cat > "$SCR_POST/postinstall" <<'EOS'
#!/bin/bash
killall -9 AudioComponentRegistrar >/dev/null 2>&1 || true
exit 0
EOS
cat > "$SCR_UNP/postinstall" <<'EOS'
#!/bin/bash
"$(dirname "$0")/hs_borrar_plugins.sh"
exit 0
EOS
cat > "$SCR_UNA/postinstall" <<'EOS'
#!/bin/bash
"$(dirname "$0")/hs_borrar_plugins.sh" --presets
exit 0
EOS
chmod +x "$SCR_PRE"/* "$SCR_POST"/* "$SCR_UNP"/* "$SCR_UNA"/*

echo "==> Creando el instalador..."
pkgbuild --nopayload --scripts "$SCR_PRE" --identifier com.hankinsstudio.collection.cleanup --version "$VERSION" "$PKGS/cleanup.pkg"
pkgbuild --root "$STAGE/AU"   --install-location "/Library/Audio/Plug-Ins/Components" --scripts "$SCR_POST" \
         --identifier com.hankinsstudio.collection.au   --version "$VERSION" "$PKGS/au.pkg"
pkgbuild --root "$STAGE/VST3" --install-location "/Library/Audio/Plug-Ins/VST3" \
         --identifier com.hankinsstudio.collection.vst3 --version "$VERSION" "$PKGS/vst3.pkg"
AAX_OUTLINE=""; AAX_CHOICE=""
if [ -n "$(ls -A "$STAGE/AAX" 2>/dev/null)" ]; then
    pkgbuild --root "$STAGE/AAX" --install-location "/Library/Application Support/Avid/Audio/Plug-Ins" \
             --identifier com.hankinsstudio.collection.aax --version "$VERSION" "$PKGS/aax.pkg"
    AAX_OUTLINE='<line choice="aax"/>'
    AAX_CHOICE='<choice id="aax" title="AAX (Pro Tools)" description="Sin firmar con PACE: solo funciona en Pro Tools Developer." start_selected="false"><pkg-ref id="com.hankinsstudio.collection.aax"/></choice><pkg-ref id="com.hankinsstudio.collection.aax">aax.pkg</pkg-ref>'
fi

cat > "$PKGS/instalar.xml" <<EOF
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
    <title>Hankins Studio Collection $VERSION</title>
    <options customize="always" require-scripts="false" hostArchitectures="arm64,x86_64"/>
    <domains enable_localSystem="true"/>
    <choices-outline>
        <line choice="cleanup"/>
        <line choice="au"/>
        <line choice="vst3"/>
        $AAX_OUTLINE
    </choices-outline>
    <choice id="cleanup" title="Quitar versiones anteriores" description="Borra cualquier versión anterior de la colección, también las de nombre antiguo. Tus presets no se tocan." start_selected="true" enabled="false">
        <pkg-ref id="com.hankinsstudio.collection.cleanup"/>
    </choice>
    <choice id="au" title="Audio Units (Logic, GarageBand…)" start_selected="true">
        <pkg-ref id="com.hankinsstudio.collection.au"/>
    </choice>
    <choice id="vst3" title="VST3 (Ableton, Cubase, Reaper…)" start_selected="true">
        <pkg-ref id="com.hankinsstudio.collection.vst3"/>
    </choice>
    $AAX_CHOICE
    <pkg-ref id="com.hankinsstudio.collection.cleanup">cleanup.pkg</pkg-ref>
    <pkg-ref id="com.hankinsstudio.collection.au">au.pkg</pkg-ref>
    <pkg-ref id="com.hankinsstudio.collection.vst3">vst3.pkg</pkg-ref>
</installer-gui-script>
EOF
productbuild --distribution "$PKGS/instalar.xml" --package-path "$PKGS" "$DIST/Hankins Studio Collection $VERSION.pkg"

echo "==> Creando el desinstalador..."
pkgbuild --nopayload --scripts "$SCR_UNP" --identifier com.hankinsstudio.uninstall.plugins --version "$VERSION" "$PKGS/un_plugins.pkg"
pkgbuild --nopayload --scripts "$SCR_UNA" --identifier com.hankinsstudio.uninstall.settings --version "$VERSION" "$PKGS/un_ajustes.pkg"
cat > "$PKGS/desinstalar.xml" <<EOF
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
    <title>Desinstalar Hankins Studio Collection</title>
    <options customize="always" require-scripts="false" hostArchitectures="arm64,x86_64"/>
    <domains enable_localSystem="true"/>
    <choices-outline>
        <line choice="plugins"/>
        <line choice="ajustes"/>
    </choices-outline>
    <choice id="plugins" title="Borrar los plugins" description="Quita todos los plugins de la colección (AU, VST3, AAX; cualquier versión y nombre) y los recibos del instalador." start_selected="true" enabled="false">
        <pkg-ref id="com.hankinsstudio.uninstall.plugins"/>
    </choice>
    <choice id="ajustes" title="Borrar también mis presets y ajustes" description="Mis presets, tema y tamaño de ventana. Márcalo solo si quieres empezar desde cero." start_selected="false">
        <pkg-ref id="com.hankinsstudio.uninstall.settings"/>
    </choice>
    <pkg-ref id="com.hankinsstudio.uninstall.plugins">un_plugins.pkg</pkg-ref>
    <pkg-ref id="com.hankinsstudio.uninstall.settings">un_ajustes.pkg</pkg-ref>
</installer-gui-script>
EOF
productbuild --distribution "$PKGS/desinstalar.xml" --package-path "$PKGS" "$DIST/Desinstalar Hankins Studio.pkg"
# Alternativa desde Terminal (doble clic): usa el mismo script de borrado
cp "$ROOT/scripts/pkg/hs_borrar_plugins.sh" "$DIST/"
cat > "$DIST/desinstalar.command" <<'EOS'
#!/bin/bash
# Desinstala Hankins Studio desde Terminal (pide la contraseña de administrador).
# Para borrar también presets y ajustes, abre Terminal y escribe:  .../desinstalar.command --presets
cd "$(dirname "$0")"
sudo bash ./hs_borrar_plugins.sh "$@"
echo "Hankins Studio desinstalado. Reinicia el DAW."
EOS
chmod +x "$DIST/desinstalar.command" "$DIST/hs_borrar_plugins.sh"

echo ""
echo "Listo, en $DIST:"
ls -1 "$DIST"
echo "Instalar: doble clic en el .pkg de la colección. Desinstalar: doble clic en «Desinstalar Hankins Studio.pkg»."
