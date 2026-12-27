#!/usr/bin/env python3
"""The merged program's assembly with the instructions this processor runs as microcode replaced by plain ones (2026-12-21).

    python3 scripts/game/plain_ops.py in.s out.s [--as-it-is]     prints what was replaced)

The Xenon runs a few instructions as microcode: some 11 cycles and up, during which neither of the core's two threads starts
anything else. Clang does not know: its processor model is the 970, where they are as good as any. In c40's fight 13% of the
game's thread's samples lay on them (2026-12-21). Replaced here:

  lha, lhax, lhau, lhaux      a signed 16-bit load        the unsigned load, then extsh
  the "." forms of and, or, nor, xor, nand, eqv, andc, orc, extsb, extsh, cntlzw, slw, srw, sraw, srawi, rlwinm, rlwnm, rlwimi
  (and of their other names)                              the plain form, then the comparison with 0 it did on the way
  andi., andis.               where the constant is one run of ones: rlwinm, then the comparison

Left alone: add., subf., neg., addic. (not microcode); andi. and andis. with other constants (they would need a register that
may not be free); shifts by a register themselves (there is nothing plain that does the same).

Debug information (most of the file: the program is stripped in the end) is left out. A line it does not know is written out
as it is. What each replacement does is checked, which
runs every kind of them before and after on the same numbers.
"""
import re
import sys
from collections import Counter

LOADS = {"lha": "lhz", "lhax": "lhzx", "lhau": "lhzu", "lhaux": "lhzux"}
RECORDS = set("and or nor xor nand eqv andc orc extsb extsh cntlzw slw srw sraw srawi rlwinm rlwnm rlwimi "
              "mr not clrlwi clrrwi slwi srwi rotlwi rotrwi rotlw extlwi extrwi inslwi insrwi clrlslwi".split())
ABOUT_NAMES = tuple("\t.%s\t" % one for one in ("weak", "globl", "hidden", "protected", "comm", "local", "set"))
LINE = re.compile(r"^(\s+)([a-z]+\.?)(\s+)([^#;]*?)\s*$")


def ones(mask):
    """(first, last) bit of the only run of ones in a 32-bit mask, counted from the left as the processor does; None: not one"""
    if not mask:
        return None
    low = (mask & -mask).bit_length() - 1
    high = mask.bit_length() - 1
    if mask >> low != (1 << (high - low + 1)) - 1:
        return None
    return 31 - high, 31 - low


def plain(name, rest, counts):
    """the lines that do what `name rest` does, or None"""
    parts = [p.strip() for p in rest.split(",")]
    target = parts[0]
    if name in LOADS:
        counts[name] += 1
        return ["%s %s" % (LOADS[name], rest), "extsh %s, %s" % (target, target)]
    if not name.endswith("."):
        return None
    base = name[:-1]
    if base in ("andi", "andis") and len(parts) == 3:
        try:
            constant = int(parts[2], 0) & 0xFFFF
        except ValueError:
            counts[name + " left"] += 1
            return None
        run = ones(constant << 16 if base == "andis" else constant)
        if run is None:
            counts[name + " left"] += 1
            return None
        counts[name] += 1
        return ["rlwinm %s, %s, 0, %d, %d" % (target, parts[1], run[0], run[1]), "cmpwi %s, 0" % target]
    if base in RECORDS:
        counts[name] += 1
        return ["%s %s" % (base, rest), "cmpwi %s, 0" % target]
    return None


def main():
    if len(sys.argv) not in (3, 4) or (len(sys.argv) == 4 and sys.argv[3] != "--as-it-is"):
        sys.exit(__doc__)
    replace = len(sys.argv) == 3
    counts = Counter()
    lines = 0
    debug = False
    with open(sys.argv[1], errors="surrogateescape") as source, open(sys.argv[2], "w", errors="surrogateescape") as out:
        for line in source:
            if line.startswith(("\t.section", "\t.text", "\t.data", "\t.bss")):
                debug = line.startswith("\t.section\t.debug")
            if line.startswith(("\t.loc\t", "\t.file\t", "\t.cfi_")):
                continue
            if debug:
                # (what is said of a name, not of a section: two weak references stood among the debug sections)
                if line.startswith(ABOUT_NAMES):
                    out.write(line)
                continue
            found = LINE.match(line) if replace and line[:1] == "\t" and line[1:2] != "." else None
            made = plain(found.group(2), found.group(4), counts) if found else None
            if made:
                for one in made:
                    out.write(found.group(1) + one.replace(" ", "\t", 1) + "\n")
                lines += len(made) - 1
            else:
                out.write(line)
    replaced = sum(n for what, n in counts.items() if not what.endswith("left"))
    left = sum(n for what, n in counts.items() if what.endswith("left"))
    print("plain_ops: %d instructions replaced by plain ones, %d more in all; %d left (a constant that is not one run of ones): %s" % (
        replaced, lines, left, ", ".join("%s %d" % one for one in counts.most_common(12))))


if __name__ == "__main__":
    main()
