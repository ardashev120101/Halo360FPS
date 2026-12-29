#!/bin/sh
# Makes the installer, ../Halo-360-FPS-Installer.html: one file that holds the game, its shaders and the licences of all that is in them (licenses/). build.sh, one folder up, runs this last.
#   sh scripts/build_installer.sh <the address of the sources>
# The two files, and the game's pictures for Aurora beside them (images/aurora, packed by scripts/xbox360/nxeart.py), are laid out as a release has them (build/release), and installer/make.py packs them. Both scripts run in the container with clang, which has Python.
set -eu
cd "$(dirname "$0")/.."
. scripts/common.sh
SOURCES=${1:?the address of the sources} RELEASE="build/release/Halo 360 FPS $VERSION" MADE=Halo-360-FPS-Installer.html
rm -rf build/release "build/$MADE"
mkdir -p "$RELEASE/on the USB drive/halo" "$RELEASE/licenses"
cp build/default.xex build/halo_shaders.bin "$RELEASE/on the USB drive/halo/"
in_clang "python3 -B scripts/xbox360/nxeart.py build/default.xex images/aurora '$RELEASE/on the USB drive/halo/nxeart'"
cp licenses/* "$RELEASE/licenses/"
in_clang "python3 -B installer/make.py '$RELEASE' '$SOURCES' 'build/$MADE'"
mv "build/$MADE" "../$MADE"
echo "the installer lies at the top of the repository: $MADE"
