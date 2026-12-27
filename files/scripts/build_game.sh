#!/bin/sh
# Builds the game alone: build/default.xex, a program of the Xbox's own system, which Aurora or another dashboard starts. build.sh, one folder up, runs this first, and then what makes the shaders and the installer.
#   sh scripts/build_game.sh
# It needs Docker, git, 6 GB of memory for its containers and about 15 minutes; the first time half an hour more, in which one of the compilers is made from its sources. After a change only what it touches is compiled again.
#
# Three kinds of code lie on one another, each with a compiler of its own (scripts/common.sh says where they come from):
#   the game                    game/, and our side of the console's layer: the files of xbox360/ whose names begin with xenon_. clang compiles them and looks at the whole program once more (scripts/game/game.py, scripts/game/merge_game.sh)
#   what works the console      the drawing, the network, the numbers over the picture, the controllers' library: libxenon's GCC (scripts/xbox360/objects.sh)
#   what calls the Xbox's own system    through the doors of xbox360/door.h: xsdk's GCC, which also makes one program of it all (scripts/xbox360/link.sh)
set -eu
cd "$(dirname "$0")/.."
. scripts/common.sh
the_libraries
the_containers
mkdir -p build/generated build/layers build/default

echo "1 of 5: the console's headers"
printf '#define HALO_VERSION_SHORT "%s"\n#define HALO_VERSION_LONG "%s"\n' "${HALO_VERSION_SHORT:-$VERSION}" "${HALO_VERSION_LONG:-Halo 360 FPS $VERSION (build ${VERSION##*.}, built $(date '+%Y-%m-%d %H:%M'))}" > build/generated/halo_version_generated.h
[ -d build/sysroot ] || in_console 'mkdir -p build/sysroot/xenon build/sysroot/usr; cp -RL /usr/local/xenon/xenon/include build/sysroot/xenon/; cp -RL /usr/local/xenon/usr/include build/sysroot/usr/'
echo "2 of 5: the game, compiled (build/compile.log says how far it is)"
in_clang 'python3 scripts/game/game.py; ninja -j "$JOBS" -f build/game.ninja > build/compile.log 2>&1 || { grep -A 20 "^FAILED" build/compile.log | head -n 40; tail -n 2 build/compile.log; exit 1; }'
echo "3 of 5: the game, made one object"
in_clang 'sh scripts/game/merge_game.sh'
echo "4 of 5: what works the console"
in_console 'sh scripts/xbox360/objects.sh build/layers > build/layers.log 2>&1 || { tail -n 20 build/layers.log; exit 1; }; sh scripts/xbox360/ours.sh build/default build/game.o $(cat build/behind.txt build/layers/objects.txt)'
echo "5 of 5: the program"
in_xsdk 'bash scripts/xbox360/link.sh build/default build/default.xex > build/default/link.log 2>&1 || { tail -n 40 build/default/link.log; exit 1; }'
[ "$(head -c 4 build/default.xex)" = XEX2 ] || { echo "NOT BUILT: build/default/link.log"; exit 1; }
echo "built: build/default.xex, $(wc -c < build/default.xex | tr -d ' ') bytes; asked for and not there: $(wc -l < build/default/missing.txt | tr -d ' ')"
