# Builds OpenCE for 32-bit big-endian PowerPC Linux (milestone 3), and runs it
# under QEMU user mode. Native on the Mac (arm64), unlike the x86 host image.
#   clang/lld 23 from apt.llvm.org (the x86 host build uses clang 23 too)
#   the PowerPC C library from Debian's cross packages, in /usr/powerpc-linux-gnu
#   SDL3 built for PowerPC with only its dummy video and audio drivers
#   (the test runs have no window or sound), installed in that sysroot
FROM debian:trixie-slim
ARG SDL_VERSION=3.4.16
RUN apt-get update -q \
 && apt-get install -y -q --no-install-recommends ca-certificates curl gnupg python3 ninja-build cmake make file \
      gcc-powerpc-linux-gnu libc6-dev-powerpc-cross libgcc-s1-powerpc-cross libatomic1-powerpc-cross qemu-user \
 && curl -fsSL https://apt.llvm.org/llvm-snapshot.gpg.key | gpg --dearmor -o /usr/share/keyrings/llvm.gpg \
 && echo "deb [signed-by=/usr/share/keyrings/llvm.gpg] https://apt.llvm.org/trixie/ llvm-toolchain-trixie-23 main" \
      > /etc/apt/sources.list.d/llvm.list \
 && apt-get update -q \
 && apt-get install -y -q --no-install-recommends clang-23 lld-23 \
 && ln -s /usr/bin/clang-23 /usr/local/bin/clang && ln -s /usr/bin/ld.lld-23 /usr/local/bin/ld.lld \
 && rm -rf /var/lib/apt/lists/*
# SDL3 for PowerPC: dummy drivers only
RUN mkdir -p /tmp/sdl && cd /tmp/sdl \
 && curl -fsSL -o sdl.tar.gz "https://github.com/libsdl-org/SDL/releases/download/release-${SDL_VERSION}/SDL3-${SDL_VERSION}.tar.gz" \
 && tar xzf sdl.tar.gz \
 && cmake -S SDL3-${SDL_VERSION} -B build -G Ninja \
      -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=ppc \
      -DCMAKE_C_COMPILER=powerpc-linux-gnu-gcc -DCMAKE_INSTALL_PREFIX=/usr/powerpc-linux-gnu \
      -DCMAKE_BUILD_TYPE=Release -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF \
      -DSDL_TEST_LIBRARY=OFF -DSDL_X11=OFF -DSDL_WAYLAND=OFF -DSDL_KMSDRM=OFF -DSDL_OPENGL=OFF \
      -DSDL_OPENGLES=OFF -DSDL_VULKAN=OFF -DSDL_PIPEWIRE=OFF -DSDL_PULSEAUDIO=OFF -DSDL_ALSA=OFF \
      -DSDL_JACK=OFF -DSDL_SNDIO=OFF -DSDL_IBUS=OFF -DSDL_HIDAPI=OFF -DSDL_HIDAPI_LIBUSB=OFF \
      -DSDL_LIBURING=OFF -DSDL_DBUS=OFF -DSDL_LIBUDEV=OFF -DSDL_GPU=OFF -DSDL_CAMERA=OFF -DSDL_UNIX_CONSOLE_BUILD=ON \
 && cmake --build build && cmake --install build \
 && cd / && rm -rf /tmp/sdl
WORKDIR /src
