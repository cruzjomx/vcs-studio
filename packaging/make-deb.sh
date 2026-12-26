#!/bin/sh
# make-deb.sh - builds dist/vcs-studio_<version>_<arch>.deb from the tree.
# (c) 2026 JCV Games
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
command -v pandoc > /dev/null || { echo "make-deb: the package carries the guide as web pages: sudo apt install pandoc"; exit 1; }
ROOT=$(cd "$(dirname "$0")/.." && pwd)
VER=$(sed -n 's/#define A26_VERSION "\(.*\)"/\1/p' "$ROOT/a26/util.h")
ARCH=$(dpkg --print-architecture)
PKG="$ROOT/dist/vcs-studio_${VER}_${ARCH}"
rm -rf "$PKG"
make -C "$ROOT" install DESTDIR="$PKG" PREFIX=/usr > /dev/null
strip "$PKG"/usr/bin/*
mkdir -p "$PKG/DEBIAN"
cat > "$PKG/DEBIAN/control" <<CTRL
Package: vcs-studio
Version: $VER
Architecture: $ARCH
Installed-Size: $(du -sk "$PKG/usr" | cut -f1)
Maintainer: JCV Games <cruzjomx@users.noreply.github.com>
Homepage: https://github.com/cruzjomx/vcs-studio
Depends: libsdl2-2.0-0, libsdl2-ttf-2.0-0, libunicorn2 | libunicorn1, gcc-arm-none-eabi, libnewlib-arm-none-eabi, make, fonts-dejavu-core
Recommends: stella, xdg-utils
Description: Atari 2600 development in C: 4K to 32K and CDFJ cartridges
 The a26 tool, the kernels and libraries for plain cartridges (4K, 8K,
 16K and 32K, with or without Superchip) and for CDFJ, templates and the
 VCS Studio editor. Includes the cc2600 compiler and assembler, the
 complete guide as web pages and a video tutorial (a26 docs, a26 docs video).
CTRL
test -s "$PKG/usr/share/vcs-studio/docs/html/guide.html"
test -s "$PKG/usr/share/vcs-studio/docs/video/vcs-studio-tutorial.mp4"
dpkg-deb --build --root-owner-group "$PKG" > /dev/null
echo "$PKG.deb"
