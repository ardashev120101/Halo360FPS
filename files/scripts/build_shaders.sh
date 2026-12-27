#!/bin/sh
# Makes build/halo_shaders.bin, the game's shaders compiled for the Xbox 360's graphics chip: the console cannot compile them itself, so it looks each one up in this file (halo/halo_shaders.bin on the drive).
#   sh scripts/build_shaders.sh
# It needs Docker, git, and ten minutes to half an hour. build.sh, one folder up, runs it only when there is no such file or something in shaders/ is newer. What it makes them from is in shaders/ (README.md there); the compiler is xost, of xsdk (https://github.com/xenosworks/xsdk, MIT licence), in libraries/xsdk.
set -eu
cd "$(dirname "$0")/.."
. scripts/common.sh
have halo360-shaders || docker build -t halo360-shaders -f scripts/docker/shaders.Dockerfile scripts/docker
the_libraries
# (on Linux what a container makes belongs to root: so build/ is there before it, and it clears away its own old files itself)
mkdir -p build
docker run --rm -v "$PWD":/w -w /w halo360-shaders sh -c "rm -rf build/shaders && make -s -C libraries/xsdk build/host/libxsc.so"
sh shaders/shader_file.sh build/shaders "$@"
cp build/shaders/halo_shaders.bin build/halo_shaders.bin
echo "build/halo_shaders.bin: $(wc -c < build/halo_shaders.bin | tr -d ' ') bytes"
