#!/bin/bash
# Instala en este Mac los plugins compilados por GitHub (los archivos grupo-*.zip
# descargados en Descargas). Solo para tu usuario; no pide contraseña.
cd ~/Downloads || exit 1
rm -rf hs_tmp && mkdir hs_tmp
for z in grupo-*.zip; do [ -f "$z" ] && unzip -oq "$z" -d hs_tmp; done
find ~/Downloads -maxdepth 3 -name 'grupo-*.tgz' -exec tar -xzf {} -C hs_tmp \;
P=~/Library/Audio/Plug-Ins; mkdir -p "$P/Components" "$P/VST3"
n=0
for b in hs_tmp/*_artefacts/Release/AU/*.component hs_tmp/*_artefacts/Release/VST3/*.vst3; do
  [ -e "$b" ] || continue
  case "$b" in *.component) d="$P/Components";; *) d="$P/VST3";; esac
  name=$(basename "$b"); rm -rf "$d/$name"; cp -R "$b" "$d/"
  xattr -dr com.apple.quarantine "$d/$name" 2>/dev/null
  codesign --force --deep --sign - "$d/$name" 2>/dev/null
  n=$((n+1))
done
killall -9 AudioComponentRegistrar 2>/dev/null
rm -rf hs_tmp
echo "LISTO: $n plugins instalados (deberian ser 38: 19 AU + 19 VST3)"
