#!/bin/sh
# scripts/game/merge_game.sh: the compiled files of the game (build/game.txt, written by scripts/game/game.py) become one object, build/game.o. Runs in the container with clang, from the folder above scripts/.
# The linker looks at the whole program at once and writes it out as the processor's instructions in words. Those that this processor runs slowly, as microcode, are replaced by plain ones (plain_ops.py). Then it is assembled, and
# the files that took no part in that look go to it as they are.
set -eu
ld.lld-23 -r -m elf32ppc --lto-O2 --lto-emit-asm -o build/merged.s @build/game.txt
python3 scripts/game/plain_ops.py build/merged.s.lto.s build/plain.s
clang --target=powerpc-unknown-elf -mcpu=970 -maltivec -c build/plain.s -o build/plain.o
sed 's/"//g' build/game.txt | while read -r one; do ! head -c 4 "$one" | grep -aq ELF || echo "\"$one\""; done > build/native.txt
ld.lld-23 -r -m elf32ppc -o build/game.o build/plain.o @build/native.txt
rm -f build/merged.s.lto.s build/plain.s build/plain.o
