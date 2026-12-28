#!/bin/bash
# scripts/xbox360/link.sh <folder> <out.xex>: <folder>/ours.o (ours.sh), the doors to the Xbox's own system and what lies behind them become one program. Runs in the container with xsdk's compiler, from the folder above scripts/.
set -euo pipefail
O=${1:?the folder} TO=${2:?the program}; T=/opt/xsdk-gcc/bin/powerpc-xsdk-elf- KIT=libraries/xsdk TITLE="Halo 360 FPS" NUMBER=0x48414C46
# what lies behind the doors, and so is compiled here: it speaks with the Xbox's own system by that system's rules
BEHIND="start/begin graphics/chip graphics/television drives/clerk crash/fault system/ground guide/guide network/net controllers/pads system/say sound/sound system/align system/steps_room"
# (names that the link itself gives: the script below, and the heap that places.h says)
grep -vxE 'door_.*|xenon_tls_begin|xenon_tls_end|ours_init_begin|ours_init_end|heap_begin' "$O/open.txt" > "$O/missing.txt" || true
HEAP=$(sed -n 's/^#define XENON_HEAP_FIRST \(0x[0-9A-Fa-f]*\)UL.*/\1/p' xbox360/places.h); [ -n "$HEAP" ] || { echo "xbox360/places.h does not say where the heap begins"; exit 1; }
# (a stand-in is ours alone: the system's side has files by some of the same names)
sed 's/.*/& ours_lacks_&/' "$O/missing.txt" > "$O/lacks.txt"; sed 's/^/ours_lacks_/' "$O/missing.txt" > "$O/stands.txt"
python3 -B scripts/xbox360/doors.py xbox360/door.h "$O/doors.S" "$O/stands.txt"
# (the kit's own link, with a place for a thread's own variables and for what runs before `main` in a C program)
awk '/^\t\.data : \{/ && !done { print "\t. = ALIGN(128);\n\t.tdata : { xenon_tls_begin = .; *(.tdata .tdata.*) *(.tbss .tbss.* .tcommon) . = ALIGN(16); xenon_tls_end = .; }\n\t.ours_init : { ours_init_begin = .; KEEP(*(SORT(.ours_init.*))) KEEP(*(.ours_init)) ours_init_end = .; }\n\t. = ALIGN(128);"; done = 1 } { print }' "$KIT/src/xsdk.ld" > "$O/link.ld"
grep -q xenon_tls_end "$O/link.ld" || { echo "xsdk.ld has another form now: no place for a thread's own variables"; exit 1; }
[ -f "$KIT/build/libxsdk.a" ] || make -C "$KIT" -j3 TOOLCHAIN=$T build/libxsdk.a
# (xsdk's linker takes only objects that its own compiler has marked, EF_PPC_XSDK: the doors keep what the mark promises. Its C library has the same names as ours: ours are nobody's business but its own. And what runs before
# `main`: ours are called by ours, xbox360/start/xenon_main.c)
R=$(${T}objdump -h "$O/ours.o" | awk '$2 ~ /^\.(init_array|ctors)/ {n = $2; sub(/^\.(init_array|ctors)/, ".ours_init", n); printf "--rename-section %s=%s ", $2, n}')
${T}objcopy --keep-global-symbol=xenon_ours_begins --redefine-syms="$O/lacks.txt" $R "$O/ours.o" "$O/ours_own.o"
python3 -c 'import struct,sys; d=bytearray(open(sys.argv[1],"rb").read()); struct.pack_into(">I",d,36,struct.unpack_from(">I",d,36)[0]|0x100); open(sys.argv[1],"wb").write(d)' "$O/ours_own.o"
# (what we call in the kernel beside xsdk's own list)
rm -rf "$O/imports"; mkdir -p "$O/imports"; python3 "$KIT/tools/gen_imports.py" scripts/xbox360/imports.txt "$O/imports"; for s in "$O"/imports/*.S; do ${T}gcc -mcpu=cell -Wa,-mregnames -c "$s" -o "${s%.S}.o"; done
F="-isystem $KIT/include -iquote $KIT/src -iquote . -std=gnu17 -mcpu=cell -fno-pic -O2 -Wall -Wextra -Werror"
# (align.c: a fraction at an odd address, by hand)
rm -f "$O"/behind_*.o
for f in $BEHIND; do
	${T}gcc $F -DALIGN_NO_VECTOR -DALIGN_SAY=line "-DALIGN_MEMORY(a)=((a) >= 0x70000000u && (a) < 0xE0000000u)" -c "xbox360/$f.c" -o "$O/behind_$(basename "$f").o" &
done
${T}gcc -mcpu=cell -Wa,-mregnames -c "$O/doors.S" -o "$O/doors.o" & for j in $(jobs -p); do wait "$j"; done
# (its name and its picture in Aurora and the dashboard)
python3 -B scripts/xbox360/title.py database "$TITLE" scripts/xbox360/icon.png "$O/title.c"; ${T}gcc -mcpu=cell -O2 -c "$O/title.c" -o "$O/behind_title.o"
${T}gcc -static -nostdlib -T "$O/link.ld" -Wl,--defsym=heap_begin="$HEAP" -Wl,-Map,"$O/whole.map" "$O"/behind_*.o "$O"/imports/*.o "$O/doors.o" "$O/ours_own.o" -Wl,--start-group -lstdc++ "$KIT/build/libxsdk.a" -lc -lm -lgcc -Wl,--end-group -o "$O/whole"
# (every atomic step by the rule that keeps clear of a fault in the processor: the compilers do not know it. Before the names are read: it adds none)
python3 -B scripts/xbox360/atomic_steps.py "$O/whole" steps_room --foreign all
${T}size "$O/whole" | tail -1; ${T}nm -n "$O/whole" > "$O/default.symbols"
python3 -B scripts/xbox360/title.py pack "$KIT/tools" $NUMBER "$TITLE" "$O/default.symbols" "$O/whole" "$TO"
