#!/usr/bin/env python3
"""The console's whole shader file, from the texts it is made of (2026-12-24). An Xbox 360 cannot compile shaders, so the game looks its programs up in this file.

    sh shaders/shader_file.sh <out folder> [--against <halo_shaders.bin>]        (runs this in the image halo360-shaders; about 5 minutes with 8 processors)

shaders/texts/ holds every text: what OpenCE's generators (game/source/platform/graphics/nv2a_psh.c, nv2a_vsh.c) write for the settings the game's own drawing asks for, collected on every map and in every game type.
A file's name is the fingerprint the console looks its program up by. list.txt says when each goes in, and in which variants (shader_build.py, shorten): "<step> <text> <variant>[s] ...", an s after a variant that
step 2 looks at. The order of the lines is the order in the file. The steps:
  1. shader_build.py        compiled with xsdk's xost: the texts of step "1" as they are and in their variants, those of step "2" in their variants alone; each with a partner that reads only what it needs
  2. shader_simple_pack.py  written anew in fewer steps where that is shorter, each compared with the one before in xsdk's simulator, as in every step below
  3. shader_hand.py         the programs that take most of the chip's time, written by hand (by_hand/)
  4. shader_lean.py         every program's registers given out anew, as few as it needs
  5. shader_pair.py         programs written for each other: smoke with a depth of its own (pairs/)
  6. shader_add.py          the texts of steps "3", "4" and "5", which came later, each step by itself: compiled, put behind the others
--against: the result must be that file, byte for byte."""
import argparse
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
TEXTS = HERE / "texts"
OWN = [("plain", "00000001"), ("show0", "00000010"), ("show1", "00000011"), ("show2", "00000012"), ("show3", "00000013"), ("showd0", "00000014"), ("showd1", "00000015")]


def run(what, *order):
    began = time.time()
    r = subprocess.run([sys.executable, str(HERE / order[0]), *map(str, order[1:])], cwd=ROOT, capture_output=True, text=True)
    last = [l for l in r.stdout.splitlines() if l.strip() and " constants, " not in l][-3:]
    print(f"{what} ({time.time() - began:.0f} s)\n    " + "\n    ".join(l[:200] for l in last), flush=True)
    if r.returncode:
        sys.exit(f"{order[0]} stopped: {r.stderr[-600:]}{r.stdout[-300:]}")


def folder(at, rows):
    """a folder with these texts and their variants.txt, as shader_build.py and shader_simplify_check.py read them"""
    at.mkdir()
    for _, name, _ in rows:
        shutil.copyfile(TEXTS / name, at / name)
    (at / "variants.txt").write_text("".join(f"{name} 0x{mask:x}\n" for _, name, masks in rows for mask in masks if mask))
    return at


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out", type=Path)
    ap.add_argument("--against", type=Path)
    args = ap.parse_args()
    out = args.out.resolve()
    if out.exists():
        sys.exit(f"{out} is there already")
    work = out / "steps"
    work.mkdir(parents=True)
    rows = [line.split() for line in (TEXTS / "list.txt").read_text().splitlines() if line and line[0] != "#"]
    of = lambda *steps: [(r[0], r[1], [int(m.rstrip("s"), 16) for m in r[2:]]) for r in rows if r[0] in steps]
    missing = {r[1] for r in rows} ^ {f.name for f in TEXTS.glob("[fv]_*.glsl")}
    if missing:
        sys.exit("list.txt and the folder of the texts do not agree: " + ", ".join(sorted(missing)[:6]))
    first = work / "first.txt"
    first.write_text("".join(f"{TEXTS / name}\n" for _, name, _ in of("1")))
    listed = folder(work / "listed", of("2"))
    # (the variants of both)
    with open(listed / "variants.txt", "a") as more:
        more.writelines(f"{name} 0x{mask:x}\n" for _, name, masks in of("1") for mask in masks)
    shorter = folder(work / "shorter", [(r[0], r[1], [int(m[:-1], 16) for m in r[2:] if m.endswith("s")]) for r in rows if r[0] in "12"])
    own = [word for name, fingerprint in OWN for word in ("--own", f"shaders/own/{name}.frag:{fingerprint}")]
    at = lambda n: work / str(n) / "halo_shaders.bin"
    run("1. compiled", "shader_build.py", first, "--listed-only", listed, "--share-code", *own, "--output", work / "1")
    run("2. written anew where shorter", "shader_simple_pack.py", at(1), work / "2", shorter)
    run("3. the programs by hand", "shader_hand.py", at(2), work / "3")
    run("4. the registers", "shader_lean.py", at(3), work / "4")
    run("5. the pairs", "shader_pair.py", at(4), work / "5", "--texts", TEXTS)
    now, empty = at(5), work / "empty"
    empty.mkdir()
    for step in ("3", "4", "5"):
        later = of(step)
        # (a corner program goes in as a whole text; the pixel programs in the variants that were asked for)
        corners, pixels = work / f"corners{step}.txt", folder(work / f"later{step}", [r for r in later if r[1][0] == "f"])
        corners.write_text("".join(f"{TEXTS / name}\n" for _, name, _ in later if name[0] == "v"))
        run(f"6. what came later ({step})", "shader_build.py", corners if corners.stat().st_size else empty, "--listed-only", pixels, "--share-code", "--output", work / f"add{step}")
        run("   put in", "shader_add.py", now, work / f"add{step}" / "halo_shaders.bin", work / f"6_{step}")
        now = work / f"6_{step}" / "halo_shaders.bin"
    shutil.copyfile(now, out / "halo_shaders.bin")
    print(f"{out / 'halo_shaders.bin'}: {os.path.getsize(now)} bytes")
    if args.against:
        same = now.read_bytes() == args.against.read_bytes()
        print("shader_file: " + ("PASS" if same else "FAIL") + f": {'the same bytes as' if same else 'not the same as'} {args.against}")
        return not same
    return 0


if __name__ == "__main__":
    sys.exit(main())
