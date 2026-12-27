# scripts/common.sh: what the scripts beside it share. Each of them goes to the folder above scripts/ first and takes this in from there. Three containers do all the work:
#   halo360-clang        clang and lld, for the game itself, made here at the first build (scripts/docker/clang.Dockerfile)
#   free60/libxenon      the console's GCC and C library, as the Free60 project publishes them
#   halo360-xsdk         xsdk's compiler, for what calls the Xbox's own system, made here at the first build (scripts/docker/xsdk.Dockerfile)
# JOBS (4): compiles at a time. A picture file of 90 MB is among them, which alone wants 3 GB.
JOBS=${JOBS:-4} CLANG=${CLANG_IMAGE:-halo360-clang} CONSOLE=${CONSOLE_IMAGE:-free60/libxenon:latest} XSDK=${XSDK_IMAGE:-halo360-xsdk}
command -v docker > /dev/null || { echo "Docker is needed"; exit 1; }
VERSION=$(head -n 1 VERSION)
in_clang() { docker run --rm -e JOBS="$JOBS" -e EXTRA_CFLAGS="${EXTRA_CFLAGS:-}" -v "$PWD":/src -w /src "$CLANG" sh -ec "$1"; }
in_console() { docker run --rm --platform linux/amd64 -e EXTRA_CFLAGS="${EXTRA_CFLAGS:-}" -v "$PWD":/src -w /src "$CONSOLE" sh -ec "$1"; }
in_xsdk() { docker run --rm -e JOBS="$JOBS" -v "$PWD":/src -w /src "$XSDK" bash -ec "$1"; }
have() { docker image inspect "$1" > /dev/null 2>&1; }
the_containers() {
	have "$CONSOLE" || docker pull --platform linux/amd64 "$CONSOLE"
	have "$CLANG" || docker build -t "$CLANG" -f scripts/docker/clang.Dockerfile scripts/docker
	have "$XSDK" || docker build -t "$XSDK" -f scripts/docker/xsdk.Dockerfile libraries/xsdk/tools/toolchain
}
# the two libraries that are submodules, at the commits this was made with. When they did not come along, as in a ZIP from GitHub, they are fetched here
library() { # <folder> <a file of it> <address> <commit>
	[ -f "libraries/$1/$2" ] || { rm -rf "libraries/$1"; git clone -q "$3" "libraries/$1" && git -C "libraries/$1" -c advice.detachedHead=false checkout -q "$4"; }
}
the_libraries() {
	library libxenon libxenon/drivers/xenos/xe.c https://github.com/Free60Project/libxenon.git 1334a0ff48c467974b84cdf5927352196cc33eab
	library xsdk Makefile https://github.com/xenosworks/xsdk.git 9e6de98f6b5d737bce0fecd2864edae94bdd2637
}
