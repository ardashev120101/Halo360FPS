# Shader toolchain for the 360's GPU: glslang (GLSL -> SPIR-V) and Python for
# xsdk's xost (SPIR-V -> Xenos shader container). xost's C compiler library
# is built in xsdk's own folder: make build/host/libxsc.so.
FROM debian:trixie-slim
RUN apt-get update -q \
 && apt-get install -y -q --no-install-recommends glslang-tools python3 gcc make libc6-dev \
 && rm -rf /var/lib/apt/lists/*
WORKDIR /src
