#!/usr/bin/env bash
# Gera CronOS-Launcher-x86_64.AppImage na raiz do projeto.
# Compile na distro mais antiga que quiser suportar: o AppImage exige glibc igual ou mais nova.
set -euo pipefail
cd "$(dirname "$0")/.."
F="${FERRAMENTAS:-build-appimage/ferramentas}"
mkdir -p "$F"
baixar() { [ -s "$F/$2" ] || curl -fL -o "$F/$2" "https://github.com/$1/releases/download/continuous/$2"; chmod +x "$F/$2"; }
baixar linuxdeploy/linuxdeploy linuxdeploy-x86_64.AppImage
baixar linuxdeploy/linuxdeploy-plugin-qt linuxdeploy-plugin-qt-x86_64.AppImage
baixar AppImage/appimagetool appimagetool-x86_64.AppImage
baixar AppImage/type2-runtime runtime-x86_64

./empacotar/ferramentas-lojas.sh "$F/lojas"

export APPIMAGE_EXTRACT_AND_RUN=1
D=build-appimage/AppDir
rm -rf "$D"
cmake -S . -B build-appimage -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr \
  -DPASTA_FERRAMENTAS="$(realpath "$F/lojas")"
cmake --build build-appimage --parallel "$(nproc)"
DESTDIR="$PWD/$D" cmake --install build-appimage
export QML_SOURCES_PATHS="$PWD/qml" QMAKE="${QMAKE:-$(command -v qmake6)}"
# O Qt abre o OpenSSL só na hora de usar, então o linuxdeploy não o percebe. Precisa ir junto: distros
# atualizadas (Arch, CachyOS, Fedora) já trocaram a versão 3 pela 4, e sem ele nada de internet funciona.
SSL="$(ldconfig -p | awk '/libssl\.so\.3 .*x86-64/ {print $NF; exit}')"
"$F/linuxdeploy-x86_64.AppImage" --appdir "$D" --plugin qt --library "${SSL:?instale o libssl3}" \
  --desktop-file "$D/usr/share/applications/cronos-launcher.desktop" \
  --icon-file "$D/usr/share/icons/hicolor/scalable/apps/cronos-launcher.svg"
"$F/appimagetool-x86_64.AppImage" --runtime-file "$F/runtime-x86_64" "$D" CronOS-Launcher-x86_64.AppImage
