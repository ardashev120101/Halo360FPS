#!/bin/sh
# scripts/xbox360/ours.sh <folder> <objects ...>: our compiled files and the C library that comes with libxenon's compiler become one object, <folder>/ours.o. What it still asks for: <folder>/open.txt. Runs in the container with that compiler.
set -eu
O=${1:?the folder}; shift; X=/usr/local/xenon; export PATH=$X/bin:$PATH; L=$X/xenon/lib/32; G=$(ls -d $X/lib/gcc/xenon/*/32)
# (the names that a file or a library defines)
defined() { xenon-nm "$@" 2> /dev/null | grep -E "^[0-9a-f]+ [TDBRWVC] " | cut -d" " -f3 | sort -u; }
# (every function that ours has as __wrap_<name> stands before the one of that name)
WRAPS=$(xenon-nm "$@" 2> /dev/null | sed -n 's/.* T __wrap_\(.*\)$/--wrap=\1/p' | sort -u | tr '\n' ' ')
xenon-ld -m elf32ppc -r $WRAPS -o "$O/ours.o" "$@" --start-group $L/libc.a $L/libm.a $G/libgcc.a --end-group
# (what libxenon brings in the C library's place, we have to bring as well: the library's own stand-ins do nothing, and the link takes them without a word)
defined $L/libc.a > /tmp/c; defined $X/usr/lib/libxenon.a > /tmp/x; defined "$@" > /tmp/o
comm -12 /tmp/c /tmp/x | comm -23 - /tmp/o > /tmp/lacks
xenon-nm "$O/ours.o" | grep -E "^[0-9a-f]+ [TW] " | cut -d" " -f3 | sort -u | comm -12 - /tmp/lacks > "$O/library_stand_ins.txt"
[ ! -s "$O/library_stand_ins.txt" ] || { echo "NOT BUILT: the C library's own stand-ins are in the program where libxenon has real ones, and we bring none:" $(cat "$O/library_stand_ins.txt"); exit 1; }
# (a weak name may be missing, and who asks for it looks first: no stand-in)
xenon-nm -u "$O/ours.o" | sed -n 's/^ *U //p' | sort -u > "$O/open.txt"
