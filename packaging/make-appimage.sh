#!/bin/sh
# make-appimage.sh - builds dist/VCS_Studio-<version>-x86_64.AppImage with the
# editor, the a26 tool, the SDK, templates and docs, plus cc2600 and dasm
# when they are installed. The ARM toolchain stays a system package
# (a26 doctor tells how to install it).
#
# Needs linuxdeploy and appimagetool (releases of the linuxdeploy and
# AppImage projects on GitHub) in PATH or in $TOOLS.
#
# (c) 2026 JCV Games
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
LINUXDEPLOY=${LINUXDEPLOY:-${TOOLS:+$TOOLS/}linuxdeploy}
APPIMAGETOOL=${APPIMAGETOOL:-${TOOLS:+$TOOLS/}appimagetool}
VER=$(sed -n 's/#define A26_VERSION "\(.*\)"/\1/p' "$ROOT/a26/util.h")
APP="$ROOT/dist/VCS_Studio.AppDir"
rm -rf "$APP"
make -C "$ROOT" install DESTDIR="$APP" PREFIX=/usr > /dev/null
for t in cc2600 dasm; do
    p=$(command -v $t || true)
    [ -n "$p" ] && install -m 755 "$p" "$APP/usr/bin/"
done
install -Dm 644 "$ROOT/packaging/vcs-studio.png" "$APP/usr/share/icons/hicolor/256x256/apps/vcs-studio.png"
sed -i '/^Icon=/d' "$APP/usr/share/applications/vcs-studio.desktop"
echo "Icon=vcs-studio" >> "$APP/usr/share/applications/vcs-studio.desktop"
# no FUSE needed for the build tools themselves
export APPIMAGE_EXTRACT_AND_RUN=1
"$LINUXDEPLOY" --appdir "$APP" -e "$APP/usr/bin/vcs-studio" -e "$APP/usr/bin/a26" \
    -d "$APP/usr/share/applications/vcs-studio.desktop" \
    -i "$APP/usr/share/icons/hicolor/256x256/apps/vcs-studio.png" > /dev/null
ARCH=x86_64 "$APPIMAGETOOL" --no-appstream "$APP" "$ROOT/dist/VCS_Studio-$VER-x86_64.AppImage" > /dev/null
echo "$ROOT/dist/VCS_Studio-$VER-x86_64.AppImage"
