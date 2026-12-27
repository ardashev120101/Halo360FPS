#!/usr/bin/env python3
"""Checks shaders/shader_simplify.py on the game's pixel shaders (2026-12-21): each text in the variants the console
asks for is compiled as it was and written anew, both programs run in the simulator on the same pixels, and the instruction
slots are counted.

    docker run --rm -v "$PWD":/w -w /w halo360-shaders python3 shaders/shader_simplify_check.py \
        [--of <hash>[:<variant>],...] [--out <report.tsv>] [--fault <name>] [folder...]

Without folders: every shader of the shader list (variants.txt). One line a shader in the report:
name, variant, slots before and after (arithmetic, texture fetches), the largest difference of a colour in 1/255, a word.
Exit 1 when one differs. About a minute.
--fault: a mistake put into the simplifier, which the check must find."""
import argparse
import glob
import math
import multiprocessing
import os
import random
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, "libraries/xsdk/xenos-toolchain")
import shader_build  # noqa: E402
import shader_simplify  # noqa: E402

ROUNDS, PIXELS = 24, 24


def compiled(text, work, name, glslang="glslangValidator", rewritten=False):
    """(program, literals) of a pixel shader's text as the generator writes it (rewritten: as shader_build.rewrite gives it)"""
    from xsc.lower import lower_ex
    from xsc.spirv import Module
    source, spirv = Path(work) / (name + ".frag"), Path(work) / (name + ".spv")
    source.write_text(text if rewritten else shader_build.rewrite(text, "frag")[0])
    r = subprocess.run([glslang, "-V", "-S", "frag", "-o", str(spirv), str(source)], capture_output=True, text=True)
    if r.returncode:
        raise ValueError("glslang: " + " ".join(l for l in r.stdout.splitlines() if "ERROR" in l)[:300])
    blob, manifest = shader_build.lowered(lower_ex, Module, spirv)
    return bytes(blob), {reg: [float(v) for v in vals] for reg, vals in manifest if isinstance(reg, int)}


def slots(blob):
    """(arithmetic, texture fetches) of a program"""
    import xdis.container as container
    import xdis.xenos_ucode as xu
    c = container.Container(blob)
    kinds = [r.kind for r in xu._decode_program(c.ucode_dwords, c.shader_type)[0]]
    return kinds.count("alu"), kinds.count("tfetch")


def constants_of(text):
    """{name: (register, how many)} of the block of constants"""
    return {name: (offset // 16, max(1, size // 16)) for name, offset, size in shader_build.rewrite(text, "frag")[1]}


def same(text, before, after, seed, whole=False, handed=None):
    """The largest difference of a colour, in 1/255; raises ValueError when they differ for good. before and after:
    (program, literals). The pixels: chance values, then the corners of what every value can be. handed: the programs are
    a trimmed pair's (shader_build.trim_pixel), which read only the handed-on values of that set, numbered from 0"""
    from xdis import simulate
    if not hasattr(simulate, "_decoded"):
        # (a program decoded once, not at every run: three quarters of the check's time was the simulator)
        simulate._decoded, decode = {}, simulate._control_flow
        simulate._control_flow = lambda blob: simulate._decoded[blob] if blob in simulate._decoded else \
            simulate._decoded.setdefault(blob, decode(blob))
    chance = random.Random(seed)
    # (the alpha test's reference matters only where a pixel can be discarded)
    where = constants_of(text)
    reference_at = where.get("alpha_reference") if "discard" in text else None
    given = shader_simplify.GIVEN
    unit_registers = {r + i for name, (r, n) in where.items() if given.get(name) == (0.0, 1.0) for i in range(n)}
    unit_registers |= {r + i for name, (r, n) in where.items() if name in ("fog_color",) for i in range(n)}
    scales = {r + i for name, (r, n) in where.items() if name == "texture_scale" for i in range(n)}
    worst = 0.0
    for turn in range(ROUNDS if not whole else ROUNDS * 4):
        corner = turn % 3 == 2
        unit = (lambda: float(chance.getrandbits(1))) if corner else (lambda: chance.choice((0.0, 1.0, chance.random(), chance.random(), chance.random())))
        lanes = []
        for _ in range(PIXELS):
            registers = {n: [unit() for _ in range(4)] for n in range(4)}
            for n in range(4, 8):
                registers[n] = [chance.uniform(-2, 2), chance.uniform(-2, 2), chance.uniform(-1, 1), chance.choice((1.0, chance.uniform(0.2, 3.0)))]
            registers[8] = [chance.uniform(-0.2, 1.2)] * 4
            if handed is not None:
                registers = {shader_build.dense(handed, bit): registers[bit] for bit in range(9) if handed >> bit & 1}
            lanes.append(registers)
        constants = {}
        for n in range(64):
            constants[n] = [unit() for _ in range(4)] if n in unit_registers else \
                [chance.choice((1.0, chance.uniform(0.5, 2.0))) for _ in range(4)] if n in scales else [chance.uniform(-1, 1) for _ in range(4)]
        salt = chance.getrandbits(30)

        def fetch(slot, at):
            # (a place that is no number, a zero-length direction into a cube map, is one place: Python hashes every NaN
            # differently, and the same program then read two texels at it)
            place = [0.0 if math.isnan(x) else max(min(round(x, 3), 1e30), -1e30) for x in list(at[:3]) + [0.0] * (3 - len(at[:3]))]
            key = hash((salt, slot, place[0], place[1], place[2])) & 0xFFFFFFFFFF
            if corner:
                return [float(key >> (7 * n) & 1) for n in range(4)]
            return [(key >> (8 * n) & 255) / 255.0 for n in range(4)]

        def run(program, reference):
            blob, literals = program
            values = dict(constants)
            if reference_at:
                values[reference_at[0]] = [float(reference)] * 4
            values.update(literals)
            return simulate.run_group(blob, [{n: list(v) for n, v in r.items()} for r in lanes], values, texture_fetch=fetch)

        references = [0]
        for number, reference in enumerate(references):
            first, second = run(before, reference), run(after, reference)
            if not number:
                alphas = [int(min(max(r.exports[0][3], 0.0), 1.0) * 255.0 + 0.5) for r in first if 0 in r.exports]
                if alphas and reference_at:
                    middle = chance.choice(alphas)
                    references += [min(max(middle + step, 0), 255) for step in (-1, 0)] + [chance.randint(0, 255)]
            for lane, (a, b) in enumerate(zip(first, second)):
                if bool(a.killed) != bool(b.killed):
                    alpha = (a.exports.get(0) or b.exports.get(0) or [0, 0, 0, 0])[3]
                    if abs((min(max(alpha, 0.0), 1.0) * 255.0 + 0.5) - round(min(max(alpha, 0.0), 1.0) * 255.0 + 0.5)) < 1e-2:
                        continue   # (on the very edge of the alpha test: the arithmetic's last bits)
                    raise ValueError("discards differ: round %d pixel %d reference %d, alpha %r" % (turn, lane, reference, alpha))
                if a.killed:
                    continue
                if set(a.exports) != set(b.exports):
                    raise ValueError("exports %s and %s" % (sorted(a.exports), sorted(b.exports)))
                for register in a.exports:
                    for channel in range(4 if register == 0 else 1):
                        x, y = a.exports[register][channel], b.exports[register][channel]
                        if math.isnan(x) and math.isnan(y):
                            continue
                        apart = abs(min(max(x, 0.0), 1.0) - min(max(y, 0.0), 1.0)) * 255.0
                        if not apart <= 0.02:
                            raise ValueError("round %d pixel %d%s: %s and %s" % (turn, lane, " (corners)" if corner else "",
                                                                                a.exports[register], b.exports[register]))
                        worst = max(worst, apart)
    return worst


def one(job):
    name, mask, path = job
    with tempfile.TemporaryDirectory() as work:
        try:
            text = shader_build.shorten(Path(path).read_text(), mask)
            before = compiled(text, work, "before")
        except Exception as e:
            return (name, mask, None, None, 0.0, "not compiled as it was: %s" % str(e)[:80])
        old = slots(before[0])
        try:
            anew = shader_simplify.simplify(text)
        except shader_simplify.Unreadable as e:
            return (name, mask, old, old, 0.0, "not read: %s" % str(e)[:60])
        try:
            after = compiled(anew, work, "after")
            new = slots(after[0])
        except Exception as e:
            return (name, mask, old, old, 0.0, "ERROR %s: %s" % (type(e).__name__, str(e)[:200]))
        try:
            worst = same(text, before, after, hash((name, mask)) & 0xFFFF)
        except ValueError as e:
            return (name, mask, old, new, 0.0, "DIFFERS %s" % str(e)[:300])
        return (name, mask, old, new, worst, "ok" if new[0] <= old[0] else "longer")


def listed(folders):
    """[(name, mask, path)]"""
    paths, wanted = {}, set()
    for folder in folders:
        for f in glob.glob(folder + "/f_*.glsl"):
            paths.setdefault(os.path.basename(f), f)
        try:
            for line in open(folder + "/variants.txt"):
                parts = line.split()
                if len(parts) == 2 and not int(parts[1], 0) >> 9:
                    wanted.add((parts[0], int(parts[1], 0) | 0x100))
        except FileNotFoundError:
            pass
    return [(n, m, paths[n]) for n, m in sorted(wanted) if n in paths]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("folders", nargs="*")
    ap.add_argument("--of")
    ap.add_argument("--out")
    ap.add_argument("--fault")
    ap.add_argument("--show", action="store_true", help="print each text written anew")
    args = ap.parse_args()
    if args.fault:
        shader_simplify.plant(args.fault)
    jobs = listed(args.folders or sorted(glob.glob("out/shader_list/maps/*")))
    if args.of:
        kept = []
        for asked in args.of.split(","):
            name, _, mask = asked.partition(":")
            kept += [j for j in jobs if j[0][2:10] == name and (not mask or j[1] == int(mask, 16))]
        jobs = kept
    if args.show:
        for name, mask, path in jobs:
            text = shader_simplify.simplify(shader_build.shorten(Path(path).read_text(), mask))
            print("%s %x\n%s" % (name, mask, text[text.index("void main()"):]))
    with multiprocessing.Pool() as pool:
        rows = pool.map(one, jobs, chunksize=1)
    if args.out:
        with open(args.out, "w") as out:
            for name, mask, old, new, worst, word in rows:
                out.write("%s\t%x\t%s\t%s\t%.4f\t%s\n" % (name[2:10], mask, "%d+%d" % old if old else "-", "%d+%d" % new if new else "-", worst, word))
    good = [r for r in rows if r[5] in ("ok", "longer")]
    bad = [r for r in rows if r[5].startswith(("DIFFERS", "ERROR"))]
    unread = [r for r in rows if r[5].startswith("not")]
    longer = [r for r in rows if r[5] == "longer"]
    if args.of or len(rows) < 12:
        for r in rows:
            print(r[0], "%x" % r[1], r[2], "->", r[3], "%.4f" % r[4], r[5])
    for r in bad[:12]:
        print(r[0], "%x" % r[1], r[2], r[3], r[5][:300])
    print("%d shaders: %d the same (largest difference %.4f of 1/255), %d differ, %d not read, %d longer than they were" % (
        len(rows), len(good), max([r[4] for r in good] or [0]), len(bad), len(unread), len(longer)))
    if good:
        before, after = sum(r[2][0] for r in good), sum(min(r[2][0], r[3][0]) for r in good)
        print("arithmetic slots of those: %d before, %d after (%.0f%%)" % (before, after, 100.0 * after / max(before, 1)))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
