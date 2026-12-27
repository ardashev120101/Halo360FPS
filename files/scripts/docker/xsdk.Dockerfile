# The compiler of xsdk (https://github.com/xenosworks/xsdk), for programs that run inside the Xbox's own system: binutils, GCC and newlib, changed by that project's patches, from their own sources. It downloads some 150 MB from
# gnu.org and sourceware.org and compiles for about half an hour, once:
#   docker build -t halo360fps-xsdk -f scripts/docker/xsdk.Dockerfile libraries/xsdk/tools/toolchain
FROM debian:trixie-slim
RUN apt-get update -q \
 && apt-get install -y -q --no-install-recommends build-essential bison flex texinfo \
      libgmp-dev libmpfr-dev libmpc-dev ca-certificates curl xz-utils patch python3 cmake ninja-build git file \
 && rm -rf /var/lib/apt/lists/*
COPY . /tmp/toolchain
RUN PREFIX=/opt/xsdk-gcc WORK=/tmp/work JOBS=$(nproc) bash /tmp/toolchain/build.sh \
      || { for log in /tmp/work/logs/*.log; do echo "== $log"; tail -n 25 "$log"; done; exit 1; }; \
    rm -rf /tmp/work /tmp/toolchain
WORKDIR /work
