#!/bin/sh
# Builds all of Halo 360 FPS from this folder alone: the game, its shaders, and the installer that a player downloads, with both in it.
#   sh build.sh
# It needs Docker, git and 6 GB of memory for its containers. The first time takes about an hour, for a compiler and all the shaders are made. After that only what was changed is made again.
#   build/default.xex                  the game         (scripts/build_game.sh)
#   build/halo_shaders.bin             its shaders      (scripts/build_shaders.sh), only when there is no such file or something in shaders/ is newer
#   ../Halo-360-FPS-Installer.html     the installer    (scripts/build_installer.sh), in the place of the one that lies there
set -eu
cd "$(dirname "$0")"
# The installer links to the sources of the game that is in it, as the licence asks. If you give out a version of your own, put your repository's address here:
SOURCES=https://github.com/ardashev120101/Halo360FPS

sh scripts/build_game.sh
if [ ! -f build/halo_shaders.bin ] || [ -n "$(find shaders -type f ! -name .DS_Store -newer build/halo_shaders.bin | head -n 1)" ]; then
	sh scripts/build_shaders.sh
else
	echo "build/halo_shaders.bin: still right, nothing in shaders/ is newer"
fi
sh scripts/build_installer.sh "$SOURCES"
