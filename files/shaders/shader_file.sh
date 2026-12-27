#!/bin/sh
# The console's shader file from its texts: shaders/shader_file.py, which says how, in the image that holds glslang and SPIR-V's tools (scripts/docker/shaders.Dockerfile).
# It needs xsdk (https://github.com/xenosworks/xsdk, MIT, at 9e6de98) in libraries/xsdk, with the compiler's library built: make -C libraries/xsdk build/host/libxsc.so
#   sh shaders/shader_file.sh <out folder> [--against <halo_shaders.bin>]
set -eu
cd "$(dirname "$0")/.."
exec docker run --rm --name "shader_file_$$" ${SHADER_CPUS:+--cpus "$SHADER_CPUS"} -v "$PWD":/w -w /w halo360-shaders nice -n 10 python3 shaders/shader_file.py "$@"
