#!/bin/sh
# make-deb.sh - builds dist/vcs-studio_<version>_<arch>.deb from the tree.
# (c) 2026 JCV Games
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
VER=$(sed -n 's/#define A26_VERSION "\(.*\)"/\1/p' "$ROOT/a26/util.h")
ARCH=$(dpkg --print-architecture)
PKG="$ROOT/dist/vcs-studio_${VER}_${ARCH}"
rm -rf "$PKG"
make -C "$ROOT" install DESTDIR="$PKG" PREFIX=/usr > /dev/null
mkdir -p "$PKG/DEBIAN"
cat > "$PKG/DEBIAN/control" <<CTRL
Package: vcs-studio
Version: $VER
Architecture: $ARCH
Maintainer: JCV Games <cruzjomx@users.noreply.github.com>
Homepage: https://github.com/cruzjomx/vcs-studio
Depends: libsdl2-2.0-0, libsdl2-ttf-2.0-0, libunicorn2 | libunicorn1, gcc-arm-none-eabi, libnewlib-arm-none-eabi, make, fonts-dejavu-core
Recommends: stella
Description: Atari 2600 development in C with CDFJ and AtariVox
 The a26 tool, the CDFJ kernel and ARM runtime, templates and the
 VCS Studio editor. Needs cc2600 and dasm (a26 doctor --install).
CTRL
dpkg-deb --build --root-owner-group "$PKG" > /dev/null
echo "$PKG.deb"
