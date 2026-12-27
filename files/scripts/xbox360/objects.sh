#!/bin/sh
# scripts/xbox360/objects.sh <folder>: all that works the console and lies between the game and the doors of the Xbox's own system (xbox360/door.h), compiled by libxenon's GCC. The files' names, in the order in which they are linked, are
# in <folder>/objects.txt. Runs in the container with that compiler, from the folder above scripts/.
#
# -mno-powerpc64 for all of it: with 64-bit values in 32-bit code this GCC now and then keeps one in the link register, and the clock interrupt of the Xbox's own system keeps only that register's low word (libraries/xsdk/docs/HARDWARE.md,
# "The console keeps only LR's low word across an interrupt"). It was so in one place of the drawing, 2026-12-25.
set -eu
OUT=${1:?the folder}
place() { sed -n "s/^#define $1 \(0x[0-9A-Fa-f]*\)UL.*/\1u/p" xbox360/places.h; }
WINDOW=$(place XENON_WINDOW) SCREENS=$(place XENON_SCREENS_AT)
[ -n "$WINDOW" ] && [ -n "$SCREENS" ] || { echo "xbox360/places.h does not say where the window and the screens are"; exit 1; }
X=/usr/local/xenon L=libraries/libxenon/libxenon/drivers P=libraries/xenon-controllers
export PATH=$X/bin:$PATH
: > "$OUT/objects.txt"
# one <object> <file> [words]: one file
one() { name=$1 from=$2; shift 2; xenon-gcc -DXENON -m32 -maltivec -fno-pic -mno-powerpc64 -mhard-float -msvr4-struct-return -O2 -iquote . -I$X/usr/include "$@" ${EXTRA_CFLAGS:-} -c "$from" -o "$OUT/$name.o"; echo "$OUT/$name.o" >> "$OUT/objects.txt"; }
SCREEN="-DXGPU_WINDOW=$WINDOW -DXGPU_SCREENS=$SCREENS"

# the drawing layer, one compile (its parts are .inl files), and the textures' layouts
for f in xgpu xtexture; do one $f xbox360/graphics/$f.c -Wall -Wextra $SCREEN; done
# libxenon's drawing file: the chip's address of a piece of memory is one line in it, which is another one inside the Xbox's own system
{ echo '#line 1 "xe.c"'; sed 's/(u32) r &~ 0x80000000/(u32) r \& 0x1FFFFFFF/' $L/xenos/xe.c; } > "$OUT/xe_here.c"; [ "$(grep -c '0x1FFFFFFF;' "$OUT/xe_here.c")" = 1 ]
one xe "$OUT/xe_here.c" -w -I$L/xenos -I$L
# the controllers' library. What its USB driver answers on libxenon, xbox360/controllers/xenon_pads.c does here
for f in src/pads src/pads_bus src/pads_motors usb/pad_state; do one "$(basename $f)" $P/$f.c -Wall -Wextra -DPADS_NO_HOST -I$P/src -I$P/usb; done
# the network: lwIP's calls on the Xbox's own sockets, with the parts of lwIP that need no network card
for f in xbox360/network/sockets xbox360/network/wire $L/lwip/core/pbuf $L/lwip/core/memp $L/lwip/core/def $L/lwip/core/ipv4/ip_addr; do
	one "net_$(basename $f)" $f.c -Wall -include stdlib.h -DLWIP_DNS=1 -DMEM_LIBC_MALLOC=1 -DMEMP_MEM_MALLOC=1
done
# the numbers over the picture
for f in xbox360/overlay/sys*.c; do one "overlay_$(basename $f .c)" $f -Wall -Wextra '-DSYS_COMMIT="xsdk"'; done
# the page of words when Halo cannot begin or go on, with the letters of libxenon's console. (No vectorizing: this GCC gets integer vector sums wrong without a warning)
one words xbox360/crash/words.c -fno-tree-vectorize -Wall -Wextra $SCREEN -I$L
# and two of libxenon's files as they come with the compiler
( cd "$OUT"; xenon-ar x $X/usr/lib/libxenon.a ucode.o cache.o ); printf '%s\n' "$OUT/ucode.o" "$OUT/cache.o" >> "$OUT/objects.txt"
