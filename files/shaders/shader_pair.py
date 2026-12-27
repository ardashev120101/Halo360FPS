#!/usr/bin/env python3
"""Puts the pairs of programs written for each other (shaders/pairs, its README says why) into a shader file (2026-12-22).

    docker run --rm -v "$PWD":/w -w /w halo360-shaders python3 shaders/shader_pair.py <halo_shaders.bin> <out folder>
        [--texts <folder>] [--plants] [--show]

The vertex program's text is the game's (not kept in this repository) with its last lines replaced; the pixel programs
are assembled by shader_hand.py. Before anything is written, the pair the file holds and the new one are run in xsdk's simulator on the
same sprites: three corners through the vertex programs, what they hand on mixed for places between them, those through the pixel
programs, with the same textures. The place, the colour (half a step of 255) and the depth (a millionth, or the old pair's own
rounding where that is more) must be the same.
A pixel program's twin, <name>.tested.txt, gives no depth: it compares it itself with the level's, of which the console has a copy
(xbox360/graphics/xgpu_visibility.inl), and throws the pixel away where the level hides it. It is put into the file beside the other, under
its fingerprint with TESTED_MIX (the console's xgpu.c has the same), and run against the old program with levels just before and behind.
--plants: mistakes in the vertex program and in each step of the pixel programs, one at a time, each of which must show."""
import argparse
import math
import random
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(Path(__file__).resolve().parent), str(ROOT / "libraries/xsdk/xenos-toolchain")]
import shader_build  # noqa: E402
import shader_hand  # noqa: E402
import shader_simple_pack as packs  # noqa: E402
import shader_valid_only  # noqa: E402
import vertex_read as vertices  # noqa: E402
import xdis.container as container  # noqa: E402
import xdis.simulate as simulate  # noqa: E402
import xdis.xenos_ucode as xu  # noqa: E402
from xsc.lower import lower_ex  # noqa: E402
from xsc.spirv import Module  # noqa: E402

TESTED_MIX = 0x3C6EF372
LEVEL = 8                               # the place of the level's depth among the chip's textures
DEPTH = shader_hand.EXPORTS["oDepth"]
FARTHEST = 16777215.0


class Vertex:
    def __init__(self, path):
        self.names, self.lines = [], {}
        for line in Path(path).read_text().splitlines():
            words = line.split()
            if not words or words[0].startswith("#"):
                continue
            if words[0] == ".of":
                self.text = words[1]
            elif words[0] == ".set":
                self.names = words[1:]
            else:
                self.lines[re.match(r"\s*(x\w+) = ", line)[1]] = line
        self.set = sum(1 << shader_hand.HANDED_ON.index(n) for n in self.names)
        assert {"x" + n for n in self.names} == set(self.lines), "%s: the set and the lines do not agree" % path

    def compiled(self, folder, plant=None):
        """{blob, literals} of the program with its last lines replaced; plant: (what, with what) in those"""
        text = next(Path(folder).rglob(self.text + ".glsl")).read_text()
        for name, line in self.lines.items():
            if plant:
                line = line.replace(*plant)
            text, n = re.subn(r"^\t%s = .*;$" % name, lambda _: line, text, flags=re.M)
            assert n == 1, "%s: %s is given %d times" % (self.text, name, n)
        text = shader_build.trim_vertex(shader_build.rewrite(text, "vert")[0], self.set)
        with tempfile.TemporaryDirectory() as work:
            source, spirv = Path(work) / "a.vert", Path(work) / "a.spv"
            source.write_text(text)
            r = subprocess.run(["glslangValidator", "-V", "-S", "vert", "-o", str(spirv), str(source)], capture_output=True, text=True)
            if r.returncode:
                raise SystemExit("%s: %s" % (self.text, r.stdout))
            blob, manifest = shader_build.lowered(lower_ex, Module, spirv)
        return {"blob": bytes(blob), "literals": [(r, tuple(float(x) for x in v)) for r, v in manifest]}


def pixel_shell(names, slots, depth):
    """a pixel program of the pair's shape as the compiler makes it: its container says what the console is to set for it"""
    text = ["#version 450"] + ["layout(location = %d) in vec4 x%s;" % (i, n) for i, n in enumerate(names)] + \
        ["layout(binding = %d) uniform sampler2D tex%d;" % (s, s) for s in slots] + ["layout(location = 0) out vec4 fragment_color;", "void main()", "{"] + \
        ["\tvec4 t%d = texture(tex%d, x%s.xy);" % (s, s, names[min(s, len(names) - 1)]) for s in slots] + \
        ["\tfragment_color = %s;" % " * ".join(["t%d" % s for s in slots] + ["x%s" % n for n in names])] + (["\tgl_FragDepth = t%d.x * x%s.w;" % (slots[-1], names[-1])] if depth else []) + ["}"]
    with tempfile.TemporaryDirectory() as work:
        source, spirv = Path(work) / "a.frag", Path(work) / "a.spv"
        source.write_text("\n".join(text) + "\n")
        subprocess.run(["glslangValidator", "-V", "-S", "frag", "-o", str(spirv), str(source)], check=True, stdout=subprocess.DEVNULL)
        return bytes(shader_build.lowered(lower_ex, Module, spirv)[0])


def pixel_made(program, old, names, handed, shell, plant=None):
    """the trimmed pixel program in the pair's form. Its texture reads are the old one's (their filters), its container the shell's"""
    entry = dict(old, handed=0x8000 | handed)
    inputs, given = shader_hand.inputs_of(entry), len(names) + bool(program.place)
    if program.place:
        inputs[program.place] = len(names)
    words, registers, literals = program.assembled(list(container.Container(bytes(old["blob"])).ucode_dwords), inputs, plant)
    raw = struct.pack(">%dI" % len(words), *words)
    c = container.Container(shell)
    head = bytearray(c.blob[:c.offset + c.sh_off])
    assert c.offset + c.sh_off + c.sh_size == len(c.blob) and c.unk1[0] == c.sh_size, "a container of another shape"
    struct.pack_into(">I", head, 8, len(raw))
    control, misc = c.program_control & ~0x3F00 | (max(registers, given) - 1) << 8, c.context_misc
    if program.place:
        # (SQ_PROGRAM_CNTL: the pixel's own values are made; SQ_CONTEXT_MISC: in which register, and that its place is among them.
        # Without that bit the place reads 0 everywhere: xsdk's docs/HARDWARE.md, "Reads at a0, and the pixel position")
        control, misc = control | 1 << 18, misc & ~0xFF00 | len(names) << 8 | 2
    struct.pack_into(">III", head, c.off_shader + 4, len(raw), control, misc)
    return dict(entry, blob=bytes(head) + raw, literals=literals)


def fetching(blob):
    """the program's vertex reads told where a vertex of sixteen inputs of four floats has them"""
    out = bytearray(blob)
    for at, location, _ in vertices.fetches_of(blob):
        w = struct.unpack(">3I", blob[at:at + 12])
        out[at:at + 12] = struct.pack(">3I", w[0] & ~(7 << 27), w[1] & ~(7 << 12 | 0x3F << 16 | 1 << 30) | 1 << 13 | 38 << 16, w[2] & 0x80000000 | 64 | location * 4 << 8)
    return bytes(out)


def turned(chance):
    """three rows of a camera: a turn and a place"""
    a, b, c = (chance.uniform(-math.pi, math.pi) for _ in range(3))
    ca, sa, cb, sb, cc, sc = math.cos(a), math.sin(a), math.cos(b), math.sin(b), math.cos(c), math.sin(c)
    rows = [[ca * cb, ca * sb * sc - sa * cc, ca * sb * cc + sa * sc], [sa * cb, sa * sb * sc + ca * cc, sa * sb * cc - ca * sc], [-sb, cb * sc, cb * cc]]
    return [r + [chance.uniform(-60, 60)] for r in rows]


def level_near(depth, chance):
    """a level's depth at a place where the sprite has this one, as the copy has it (24 bits): just before it, just behind, or anywhere"""
    here = int(min(max(depth, 0.0), 1.0) * FARTHEST + 0.5)
    step = int(chance.choice((60, 200, 5000)) + here * 1e-5)
    return min(max(chance.choice((here - step, here + step, here - step, here + step, 0, int(FARTHEST), chance.randrange(1 << 24))), 0), int(FARTHEST))


def compared(old, new, seed, adds, rounds=60, tested=False):
    """old, new: (vertex entry, pixel entry). The largest difference of a colour in 1/255 and of a depth; ValueError where they differ too much.
    tested: the new one gives no depth and throws away what the level hides"""
    chance, worst, deepest = random.Random(seed), 0.0, 0.0
    hidden_seen = shown_seen = 0
    sides = [(fetching(v["blob"]), dict((r, list(x)) for r, x in v["literals"]), p["blob"], dict((r, list(x)) for r, x in p["literals"]),
              len(shader_hand.inputs_of(p))) for v, p in (old, new)]
    for turn in range(rounds):
        near, far = chance.choice((0.0625, 0.05, 0.004)), chance.choice((1024.0, 400.0, 100.0))
        size, view = far * FARTHEST / (far - near), turned(chance)
        eye = [chance.uniform(-1, 1) for _ in range(3)]
        ahead = [x / math.sqrt(sum(e * e for e in eye)) for x in eye]
        inverse = turned(chance)
        constants = {i: [chance.uniform(-2, 2) for _ in range(4)] for i in range(256)}
        constants.update({184: inverse[0], 185: inverse[1], 186: inverse[2]})
        constants[33] = [size, -size * near, chance.choice((0.0, chance.uniform(0.01, 0.5), chance.uniform(0.5, 6.0))), near + 0.01]
        # the sprite's corners in the viewer's space, and how far away each is
        middle, distance = [chance.uniform(-20, 20) for _ in range(3)], chance.choice((chance.uniform(near + 0.02, 1.0), chance.uniform(1.0, 60.0)))
        corners = [[m + chance.uniform(-2, 2) for m in middle] for _ in range(3)]
        world = [[sum(r[k] * p[k] for k in range(3)) + r[3] for r in inverse] for p in corners]
        tilt = chance.choice((0.0, 0.0, 1.0))
        flat = [sum(a * p for a, p in zip(ahead, w)) for w in world]
        if not tilt:
            # (facing the screen, as nearly every one does: all corners as far away. The plane of the depth is laid so)
            constants[34] = [0.0, 0.0, 0.0, distance]
        else:
            constants[34] = ahead + [distance - min(flat)]
        colour = [chance.choice((0.0, 1.0, chance.random(), chance.random())) for _ in range(4)]
        inputs = [[p + [1.0]] + [[chance.uniform(-1, 1) for _ in range(4)] for _ in range(15)] for p in corners]
        for corner, i in enumerate(inputs):
            i[4], i[9], i[11] = [chance.random(), chance.random(), 0.0, 1.0], colour, [float(corner & 1), float(corner >> 1), 0.0, 1.0]
        memory = b"".join(struct.pack(">4f", *x) for i in inputs for x in i)
        waves = {s: [[chance.uniform(-4, 4) for _ in range(2)] + [chance.uniform(0, 6.3)] for _ in range(4)] for s in (0, 1)}
        off = {255: [0.0] * 4}

        level = {}

        def fetch(slot, at):
            if slot == LEVEL:
                if (at[0], at[1]) not in level:
                    raise ValueError("the level's depth read at %s, which is no pixel's place" % (at[:2],))
                word = level[at[0], at[1]] << 8 | chance.randrange(256)
                return [(word >> bits & 255) / 255.0 for bits in (0, 8, 16, 24)]
            place = [0.0 if x != x else max(min(x, 1e6), -1e6) for x in list(at)[:2]]
            wave = [min(max(0.5 + 0.8 * math.sin(w[0] * place[0] + w[1] * place[1] + w[2]), 0.0), 1.0) for w in waves[slot]]
            return wave if slot == 0 else [wave[0], wave[1], 1.0, 1.0]

        weights = []
        for _ in range(16):
            w = [chance.random() + 1e-3 for _ in range(3)]
            weights.append([x / sum(w) for x in w])
        given = {n: [chance.choice((0.0, 1.0, chance.random())) for _ in range(4)] for n in range(20)}
        given[20] = [0.0] * 4
        results = []
        for vertex, vertex_literals, pixel, pixel_literals, count in sides:
            # (the fade by height, constants after the 192 and the viewport's: off)
            held = {**constants, **{196: [0.0] * 4}, **vertex_literals}
            out = [simulate.run(vertex, {0: [float(n), 0.0, 0.0, 0.0]}, held, lambda n_, f, i: vertices.read(memory, f, i)) for n in range(3)]
            lanes = [{r: [sum(w[k] * out[k].exports[r][c] for k in range(3)) for c in range(4)] for r in range(count)} for w in weights]
            lanes += [{r: [0.0] * 4 for r in range(count)} for _ in range(-len(lanes) % 4)]
            if tested and results:
                # (the level's depth at each place, by the old program's; the place itself, its signs what they may be)
                for n, (lane, was) in enumerate(zip(lanes, results[0][1])):
                    x, y = float(n * 71 % 1280), float(n * 37 % 720)
                    level[x, y] = level_near(was.exports[DEPTH][0], chance)
                    lane[count] = [chance.choice((x, -x)), chance.choice((y, -y)), chance.random(), chance.random()]
            drawn = simulate.run_group(pixel, [{r: list(v) for r, v in lane.items()} for lane in lanes], {**given, **pixel_literals}, texture_fetch=fetch)
            results.append(([o.exports[62] for o in out], drawn, lanes))
        (places, one, _), (places2, two, handed) = results
        for a, b in zip(places, places2):
            if max(abs(x - y) / max(1.0, abs(x)) for x, y in zip(a, b)) > 2e-5:
                raise ValueError("round %d: a corner at %s, was %s" % (turn, b, a))
        for lane, (a, b) in enumerate(zip(one, two)):
            channels = 3 if adds else 4
            clamped = [[min(max(x, 0.0), 1.0) for x in r.exports[0][:channels]] for r in (a, b)]
            if tested:
                x, y = float(lane * 71 % 1280), float(lane * 37 % 720)
                passes = int(min(max(a.exports[DEPTH][0], 0.0), 1.0) * FARTHEST + 0.5) >= level[x, y]
                nothing = (max(clamped[0]) if adds else clamped[0][3]) * 255.0 < 0.5 or a.killed
                if passes == b.killed and not nothing:
                    raise ValueError("round %d place %d: %s, the sprite at %r, the level at %r" % (turn, lane, "hidden" if b.killed else "shown",
                                                                                              a.exports[DEPTH][0], level[x, y] / FARTHEST))
                hidden_seen += not passes
                shown_seen += passes
                if not passes or a.killed or b.killed:
                    continue
                b.exports[DEPTH] = a.exports[DEPTH]
            if a.killed != b.killed:
                # (thrown away: a colour that would have changed nothing)
                shown = clamped[1 if a.killed else 0]
                if (max(shown) if adds else shown[3]) * 255.0 >= 0.5:
                    raise ValueError("round %d place %d: thrown away %s, was %s" % (turn, lane, b.killed, a.killed))
                continue
            if a.killed:
                continue
            apart = max(abs(x - y) for x, y in zip(*clamped)) * 255.0
            depths = [min(max(r.exports[DEPTH][0], 0.0), 1.0) for r in (a, b)]
            # (both take the reach off the distance, in numbers of 24 bits: near the eye, where little is left of a large distance, the
            # old one's own last bits are off by as much)
            _, place, row = (handed[lane][r] for r in range(3))
            left = row[0] + row[1] * fetch(1, place[2:4])[1]
            if not abs(depths[0] - depths[1]) <= max(1e-6, 2.5e-7 * row[0] / max(left, near)):
                raise ValueError("round %d place %d: depth %r, was %r" % (turn, lane, depths[1], depths[0]))
            if not apart <= 0.5:
                raise ValueError("round %d place %d: colour %s, was %s" % (turn, lane, clamped[1], clamped[0]))
            worst, deepest = max(worst, apart), max(deepest, abs(depths[0] - depths[1]))
    if tested and min(hidden_seen, shown_seen) < rounds * 3:
        raise ValueError("a level before and behind too seldom: %d and %d" % (hidden_seen, shown_seen))
    return worst, deepest


VERTEX_PLANTS = [("oD0.w", "1.0"), ("oT1.xy", "oT0.xy"), ("oT3.y", "-oT3.y"), ("oT3.z", "oT3.z * 1.001"), ("1.0 - c[33].x", "1.0 - c[33].x * 1.00001"), ("-c[33].y", "c[33].y")]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pack")
    ap.add_argument("out")
    ap.add_argument("--texts", default=str(ROOT / "out/shaders_all"))
    ap.add_argument("--plants", action="store_true")
    ap.add_argument("--show", action="store_true")
    args = ap.parse_args()
    entries, report, bad = packs.read_pack(args.pack), [], 0
    where = {(e["hash"], e["stage"]): n for n, e in enumerate(entries)}
    steps = lambda e: sum(r.kind == "alu" for r in xu._decode_program(container.Container(bytes(e["blob"])).ucode_dwords, "pixel")[0])
    for folder in sorted(p for p in (Path(__file__).resolve().parent / "pairs").iterdir() if p.is_dir()):
        vertex = Vertex(folder / "vertex.txt")
        whole_vertex = int(vertex.text[2:], 16)
        partner = lambda handed: whole_vertex ^ ((((handed & 0x1FF) + 1) * shader_build.VERTEX_TRIM_MIX) & 0xFFFFFFFF)
        if (partner(vertex.set), 0) in where:
            raise SystemExit("%s: another program may ask this vertex program for the set %s" % (folder.name, vertex.names))
        new_vertex, was = dict(vertex.compiled(args.texts), hash=partner(vertex.set), stage=0, handed=0x8000 | vertex.set), {}
        for path in sorted(folder.glob("*.txt"), key=lambda p: (".tested" in p.name, p.name)):
            if path.name == "vertex.txt":
                continue
            program = shader_hand.Program(path)
            whole = shader_build.variant_fingerprint(int(program.text[2:], 16), program.variant)
            at = where.get((whole ^ shader_build.TRIM_MIX, 1))
            if at is None:
                print("%s/%s: not in the file" % (folder.name, path.stem))
                continue
            # (the programs as the file came, for the twins too)
            tested, old = ".tested" in path.name, was.setdefault(at, entries[at])
            old_vertex = entries[where[(partner(old["handed"]), 0)]]
            shell = pixel_shell(vertex.names, (0, 1), not tested)
            new = pixel_made(program, old, vertex.names, vertex.set, shell)
            if args.show:
                print("== %s\n%s" % (path.stem, xu.disassemble(container.Container(new["blob"]).ucode_dwords, "pixel")))
            if tested:
                new["hash"] = old["hash"] ^ TESTED_MIX
                if (new["hash"], 1) in where:
                    raise SystemExit("%s: another program has its fingerprint" % path.stem)
            colour, depth = compared((old_vertex, old), (new_vertex, new), whole, program.adds, tested=tested)
            report.append("%08x\t%s/%s\t%d\t%d\t%d\t%d\t%.3f\t%.1e" % (new["hash"], folder.name, path.stem, steps(old), steps(new), len(shader_hand.inputs_of(old)),
                                                                     len(vertex.names), colour, depth))
            if args.plants:
                tries = [("vertex: %s for %s" % (b, a), dict(vertex.compiled(args.texts, (a, b)), hash=0, stage=0, handed=0), new) for a, b in VERTEX_PLANTS]
                arithmetic = [line for _, line in program.steps if not line.startswith(("tfetch", "texel"))]
                tries += [("sign of: %s" % arithmetic[n], new_vertex, pixel_made(program, old, vertex.names, vertex.set, shell, n)) for n in range(len(arithmetic))]
                for what, v, p in tries:
                    try:
                        compared((old_vertex, old), (v, p), whole, program.adds, rounds=30, tested=tested)
                        print("%s: NOT FOUND: %s" % (path.stem, what))
                        bad += 1
                    except ValueError as e:
                        print("%s: found: %s (%s)" % (path.stem, what, str(e)[:90]))
            elif tested:
                entries.append(new)
            else:
                entries[at] = new
        entries.append(new_vertex)
    head = "fingerprint\tprogram\tsteps before\tsteps now\thanded on before\thanded on now\tlargest difference in 1/255\tof a depth"
    print(head + "\n" + "\n".join(report))
    if args.plants:
        print("planted mistakes: %s" % ("%d NOT FOUND" % bad if bad else "all found"))
        return bad != 0
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    shader_build.write_pack(out / "halo_shaders.bin", entries, share=True)
    (out / "pairs.tsv").write_text(head + "\n" + "\n".join(report) + "\n")
    print("%d pixel programs changed, %d entries: %s" % (len(report), len(entries), out / "halo_shaders.bin"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
