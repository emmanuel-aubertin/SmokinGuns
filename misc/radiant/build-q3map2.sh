#!/bin/sh
# Build NetRadiant-custom's q3map2 with q3map2-hdr.patch (-hdr: an unclamped
# .hdr copy of each external lightmap, which the engine loads when
# r_hdrLightmaps is on).
#
# Windows, from the "MSYS2 MINGW64" shell:
#   pacman -S --needed make git mingw-w64-x86_64-{gcc,libxml2,libpng,libjpeg-turbo,assimp,glib2,pkgconf}
#   sh misc/radiant/build-q3map2.sh
#
# The source goes in build/netradiant-custom, at the commit of the
# NetRadiant-custom release the gamepack is used with (q3map2 -help prints
# it), so the result runs beside that release's q3map2.exe, with its DLLs.
set -e

commit=68ecbed64b7be78741878c730279b5471d978c7c
here=$(cd "$(dirname "$0")" && pwd)
src=$here/../../build/netradiant-custom

if [ ! -d "$src/.git" ]; then
	mkdir -p "$src"
	git -C "$src" init -q
	git -C "$src" remote add origin https://github.com/Garux/netradiant-custom.git
fi
cd "$src"
git fetch --depth 1 origin "$commit"
git checkout -q -f "$commit"
git apply "$here/q3map2-hdr.patch"

make MAKEFILE_CONF=msys2-Makefile.conf DEPENDENCIES_CHECK=off DOWNLOAD_GAMEPACKS=no \
	INSTALL_DLLS=no BUILD=release binaries-q3map2 -j"$(nproc)"

echo
echo "Built $src/install/q3map2.exe"
echo "Run misc/radiant/install-radiant.ps1 again: it copies it beside NetRadiant-custom's"
echo "q3map2.exe as q3map2-hdr.exe, for the build menu's HDR entries."
