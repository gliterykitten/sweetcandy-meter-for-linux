#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds SweetCandy-<version>-x86_64.AppImage with linuxdeploy and its Qt plugin.
#
#   packaging/appimage/build-appimage.sh [OUT_DIR]
#   BM_RELEASE_LABEL=rc1 packaging/appimage/build-appimage.sh   (pre-release label)
#
# Needs: cmake, ninja, the Qt 6 development packages (base, declarative, svg)
# the Qt Wayland plugin (qt6-wayland), the Qt image plugins for WebP
# (qt6-image-formats-plugins), pipewire and rnnoise development
# files. linuxdeploy is downloaded once into build-appimage/tools.
# Build rnnoise 0.2 with ./configure --enable-x86-rtcd: it then picks its
# AVX2 or SSE4.1 code at run time (same model, a third less CPU per voice
# channel than the plain C build; the script warns when that is missing).
#
# Qt, rnnoise and the other libraries come inside the AppImage. PipeWire's
# client library does not: it must match the PipeWire running on the computer,
# so the system's copy is used (every desktop that can run SweetCandy has it).
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
out="$(realpath -m "${1:-$root}")"
work="$root/build-appimage"
tools="$work/tools"
appdir="$work/AppDir"
mkdir -p "$tools" "$out"

fetch() {   # name url
  [ -x "$tools/$1" ] && return
  curl -fsSL --retry 3 -o "$tools/$1" "$2"
  chmod +x "$tools/$1"
}
base=https://github.com/linuxdeploy
fetch linuxdeploy-x86_64.AppImage "$base/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage"
fetch linuxdeploy-plugin-qt-x86_64.AppImage \
  "$base/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage"
fetch linuxdeploy-plugin-appimage-x86_64.AppImage \
  "$base/linuxdeploy-plugin-appimage/releases/download/continuous/linuxdeploy-plugin-appimage-x86_64.AppImage"

cmake -S "$root" -B "$work/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr \
  -DBM_BUILD_GUI=ON -DBM_BUILD_TESTS=OFF -DBM_RELEASE_LABEL="${BM_RELEASE_LABEL:-}"
cmake --build "$work/build"
rnn="$(ldd "$work/build/bunnymix" | awk '/librnnoise/{print $3}')"
if [ -n "$rnn" ] && command -v objdump >/dev/null && [ "$(objdump -d "$rnn" 2>/dev/null | grep -c ymm)" = 0 ]; then
  echo "warning: $rnn has no AVX2 code (built without --enable-x86-rtcd?): denoising will cost more CPU" >&2
fi
rm -rf "${appdir:?}"
DESTDIR="$appdir" cmake --install "$work/build"
rm -rf "${appdir:?}/usr/lib/systemd"     # the engine service is for installed copies only
version="$(sed -n 's/^project([^)]*VERSION \([0-9.]*\).*/\1/p' "$root/CMakeLists.txt")"
label="$(sed -n 's/^BM_RELEASE_LABEL:STRING=//p' "$work/build/CMakeCache.txt")"
[ -n "$label" ] && version="$version-$label"
[ -n "$version" ] || version=dev

qtbin="$(dirname "$(command -v qmake6 2>/dev/null || echo /usr/lib/qt6/bin/qmake)")"
plugins="$(qmake6 -query QT_INSTALL_PLUGINS 2>/dev/null || echo /usr/lib/x86_64-linux-gnu/qt6/plugins)"
[ -e "$plugins/platforms/libqwayland-generic.so" ] || {
  echo "The Qt Wayland plugin is missing (install qt6-wayland): the AppImage would not run on Wayland." >&2; exit 1; }
[ -e "$plugins/imageformats/libqwebp.so" ] || {
  echo "The Qt WebP plugin is missing (install qt6-image-formats-plugins): WebP backgrounds would not load." >&2; exit 1; }

export APPIMAGE_EXTRACT_AND_RUN=1           # no FUSE needed to run the tools
export QML_SOURCES_PATHS="$root/qml"
export EXTRA_QT_MODULES="svg;waylandcompositor"
export EXTRA_QT_PLUGINS="svg;wayland-shell-integration;wayland-decoration-client;wayland-graphics-integration-client"
export EXTRA_PLATFORM_PLUGINS="libqwayland-egl.so;libqwayland-generic.so"
export QMAKE="${QMAKE:-$(command -v qmake6 || echo "$qtbin/qmake")}"
export LDAI_OUTPUT="SweetCandy-$version-x86_64.AppImage" OUTPUT="SweetCandy-$version-x86_64.AppImage"
export LINUXDEPLOY_OUTPUT_VERSION="$version"
cd "$out"
"$tools/linuxdeploy-x86_64.AppImage" --appdir "$appdir" \
  --executable "$appdir/usr/bin/bunnymix" --executable "$appdir/usr/bin/bunnymix-engine" \
  --desktop-file "$appdir/usr/share/applications/sweetcandy.desktop" \
  --icon-file "$appdir/usr/share/icons/hicolor/256x256/apps/sweetcandy.png" \
  --exclude-library 'libpipewire-0.3.so*' \
  --plugin qt
# The AppImage's own icon (.DirIcon) must be a PNG.
rm -f "${appdir:?}/sweetcandy.svg"
cp "$appdir/usr/share/icons/hicolor/256x256/apps/sweetcandy.png" "$appdir/sweetcandy.png"
ln -sf sweetcandy.png "$appdir/.DirIcon"
"$tools/linuxdeploy-x86_64.AppImage" --appdir "$appdir" --output appimage
echo "Built $out/SweetCandy-$version-x86_64.AppImage"
