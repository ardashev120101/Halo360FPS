#!/usr/bin/env python3
"""doors.py <door.h> <out.S> [names that nobody offers, one a line]: the converters between the two sides of a program made with xsdk (door.h says what they are).

For each DOOR(name) of the page: door_name, which ours calls, puts a frame of Microsoft's kind between and goes to behind_name. A function by Microsoft's rules may write its arguments into its caller's frame and change the
condition fields 2 to 4, in which our compiler keeps values; and while it runs, other threads of ours may have turns, so register 2, by which ours finds a thread's own variables, is kept here as well.
For each name of the third file: a function that says once, by door_not_there, that it was called and is not there, and answers 0.
door_enter(entry, argument, tls): the other way, once for each thread: from the system's side into ours. What Microsoft's rules want back and ours do not keep is kept."""
import os
import re
import sys

OUT = """	.globl door_{0}
	.type door_{0}, @function
door_{0}:
	mflr 0
	mfcr 12
	stw 0, 4(1)
	stwu 1, -112(1)
	stw 12, 96(1)
	stw 2, 100(1)
	bl behind_{0}
	lwz 12, 96(1)
	lwz 2, 100(1)
	addi 1, 1, 112
	lwz 0, 4(1)
	mtcrf 0x38, 12
	mtlr 0
	blr
	.size door_{0}, . - door_{0}
"""
ENTER = """	.globl door_enter
	.type door_enter, @function
door_enter:
	mflr 0
	std 0, -8(1)
	stwu 1, -416(1)
	std 2, 384(1)
""" + "".join(f"	std {n}, {(n - 14) * 8 + 112}(1)\n" for n in range(14, 32)) + "".join(f"	li 11, {(n - 14) * 16 + 272}\n	stvx {n}, 11, 1\n" for n in range(14, 20)) + """	mr 11, 3
	mr 3, 4
	mr 2, 5
	mtctr 11
	bctrl
""" + "".join(f"	li 11, {(n - 14) * 16 + 272}\n	lvx {n}, 11, 1\n" for n in range(14, 20)) + "".join(f"	ld {n}, {(n - 14) * 8 + 112}(1)\n" for n in range(14, 32)) + """	ld 2, 384(1)
	addi 1, 1, 416
	ld 0, -8(1)
	mtlr 0
	blr
	.size door_enter, . - door_enter
"""
MISSING = """	.globl {0}
	.type {0}, @function
{0}:
	lis 3, .Lname{1}@ha
	addi 3, 3, .Lname{1}@l
	b not_there
	.size {0}, . - {0}
"""
NOT_THERE = """not_there:
	mflr 0
	stw 0, 4(1)
	stwu 1, -16(1)
	bl door_not_there
	addi 1, 1, 16
	lwz 0, 4(1)
	mtlr 0
	li 3, 0
	li 4, 0
	blr
"""


def doors(text):
    """every DOOR(name) with its arguments, refused when one could not go through the converter"""
    text = re.sub(r"/\*.*?\*/", " ", text, flags=re.S)
    # (what stands between "#ifdef <word>" and "#endif", with no other such line in it, is there for a program that is compiled with that word alone: FLAGS, of link.sh)
    flags = os.environ.get("FLAGS", "").split()
    text = re.sub(r"(?m)^#ifdef (\w+)\n((?:(?!#).*\n)*)#endif.*$", lambda found: found[2] if f"-D{found[1]}" in flags else "", text)
    text = "\n".join(line for line in text.split("\n") if not line.startswith("#"))
    found = []
    for result, name, arguments in re.findall(r"([\w \*]+?)\bDOOR\((\w+)\)\(((?:[^()]|\([^()]*\))*)\);", text):
        parts = [a for a in re.split(r",(?![^()]*\))", arguments) if a.strip() and a.strip() != "void"]
        for a in [result] + parts:
            if re.search(r"\b(float|double|u?int64_t|long long|real|\.\.\.)\b|\.\.\.", a) and "*" not in a:
                sys.exit(f"doors.py: {name}: '{a.strip()}' cannot go through a door (whole numbers of 32 bits and pointers only)")
            if re.search(r"\bstruct\s+\w+\s+\w+$", a.strip()) and "*" not in a:
                sys.exit(f"doors.py: {name}: a structure cannot go through a door by value")
        if len(parts) > 8:
            sys.exit(f"doors.py: {name}: more than eight arguments")
        found.append(name)
    if len(found) != len(set(found)) or len(found) != len(re.findall(r"\bDOOR\(\w+\)\(", text)):
        sys.exit("doors.py: a door that could not be read, or one that is there twice")
    return found


def main():
    names = doors(open(sys.argv[1]).read())
    missing = [n for n in open(sys.argv[3]).read().split() if n] if len(sys.argv) > 3 else []
    out = ["	.text\n"] + [OUT.format(n) for n in names] + [ENTER, NOT_THERE if missing else ""] + [MISSING.format(n, i) for i, n in enumerate(missing)]
    out += ["	.section .rodata\n"] + [f'.Lname{i}:	.string "{n}"\n' for i, n in enumerate(missing)]
    open(sys.argv[2], "w").write("".join(out))
    print(f"doors: {len(names)}; {len(missing)} names of ours that nobody offers yet")


if __name__ == "__main__":
    main()
