#!/usr/bin/env python3
"""Puts the pixel programs written by hand (shaders/by_hand/*.txt, its README says how) into a shader file (2026-12-22).

    build/plot-venv/bin/python shaders/shader_hand.py <halo_shaders.bin> <out folder> [--show] [--of <name>] [--plants]

Each program replaces the entries the file holds for its text and variant, the whole one and the trimmed one (which reads only
the handed-on values it needs), keeping their containers, texture reads and fingerprints. First both are run on the same
pixels in xsdk's simulator (same()): directions of length one where the game's textures hold such, chance everywhere else; one
that differs stops the tool. Writes <out folder>/halo_shaders.bin and hand.tsv.
--plants: no file; every arithmetic step of every program with the sign of its first source turned round, one at a time, which
the check must find. A step whose sign shows nowhere is marked "(sign free: why)" in the file."""
import argparse
import math
import random
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(ROOT / "libraries/xsdk/xenos-toolchain"))
import shader_build  # noqa: E402
import shader_simple_pack as packs  # noqa: E402
import xasm.encode as enc  # noqa: E402
import xdis.container as container  # noqa: E402
import xdis.simulate as simulate  # noqa: E402
import xdis.xenos_ucode as xu  # noqa: E402

CF, V, S = xu.ControlFlowOpcode, xu.AluVectorOpcode, xu.AluScalarOpcode
VECTOR = {"add": V.kAdd, "mul": V.kMul, "max": V.kMax, "min": V.kMin, "mad": V.kMad, "dp3": V.kDp3, "dp4": V.kDp4, "dp2add": V.kDp2Add,
          "cube": V.kCube, "max4": V.kMax4, "kill_gt": V.kKillGt, "kill_ge": V.kKillGe, "cndge": V.kCndGe, "cndgt": V.kCndGt, "sge": V.kSge}
SCALAR = {"adds": S.kAdds, "muls": S.kMuls, "maxs": S.kMaxs, "mins": S.kMins, "subs": S.kSubs, "rcp": S.kRcp, "adds_prev": S.kAddsPrev,
          "muls_prev": S.kMulsPrev, "subs_prev": S.kSubsPrev, "rsq": S.kRsq}
WITH_CONSTANT = {"mulsc": S.kMulsc0, "addsc": S.kAddsc0, "subsc": S.kSubsc0}
CHANNEL = {"x": 0, "y": 1, "z": 2, "w": 3}
FIRST_LITERAL = 36
EXPORTS = {"oC0": 0, "oDepth": 61}


class Source:
    """a source as it is written: [-][|]name[.channels][|]"""
    def __init__(self, text, registers, literals):
        m = re.fullmatch(r"(-?)(\|?)(oC0|[A-Za-z]\w*)(?:\.([xyzw]{1,4}))?(\|?)", text.strip())
        if not m or m[2] != m[5]:
            raise ValueError("not a source: %r" % text)
        self.minus, self.size, name, self.channels = bool(m[1]), bool(m[2]), m[3], m[4] or "xyzw"
        if re.fullmatch(r"c\d+", name):
            self.temp, self.register = False, int(name[1:])
        elif name in literals:
            self.temp, self.register = False, literals[name][0]
        else:
            self.temp, self.register = True, registers(name)

    def vector(self, i):
        want = self.channels if len(self.channels) == 4 else self.channels * 4 if len(self.channels) == 1 else (self.channels + self.channels[-1] * 4)[:4]
        return {"src%d_reg" % i: self.register | (0x80 if self.size else 0), "src%d_is_temp" % i: self.temp,
                "src%d_swizzle" % i: sum(((CHANNEL[c] - k) & 3) << (2 * k) for k, c in enumerate(want)), "src%d_negate" % i: self.minus}


def pair(a, b):
    """a scalar step's two numbers, from one register: the swizzle of the third source"""
    return ((CHANNEL[a] - 3) & 3) << 6 | (CHANNEL[b] & 3)


class Program:
    def __init__(self, path):
        self.name, self.literals, self.steps, self.adds, self.unit = Path(path).stem, {}, [], 0, set()
        self.given, self.grey, self.free, self.place = {}, [], set(), None
        self.direction, self.falls, self.one = set(), {}, set()
        for number, line in enumerate(Path(path).read_text().splitlines(), 1):
            free = "(sign free" in line
            line = line.split("#")[0].split(";")[0].strip()
            if not line:
                continue
            words = line.split()
            if words[0] == ".of":
                self.text, self.variant = words[1], int(words[2], 16)
            elif words[0] == ".grey":
                self.grey = [int(w[1:]) for w in words[1:]]
            elif words[0] in (".adds", ".fades", ".covers"):
                # (how many channels of the colour count: thrown away or nearly 0 in all of them is the same picture)
                self.adds = 3 if words[0] == ".adds" else 4
            elif words[0] == ".given":
                self.given[int(words[1][1:])] = [float(w) for w in words[2:6]]
            elif words[0] == ".unit":
                self.unit = {int(w) for w in words[1:]}
            elif words[0] == ".direction":
                self.direction = {int(w) for w in words[1:]}
            elif words[0] == ".falls":
                self.falls[int(words[1])] = [float(w) for w in words[2:]]
            elif words[0] == ".one":
                self.one = set(words[1:])
            elif words[0] == ".brighter":
                pass    # (what of the polynomial's numbers is not the texture's)
            elif words[0] == ".place":
                # (the pixel's own column and row, which the chip gives in the register after the values handed on: made() asks for it)
                self.place = words[1]
            elif words[0] == ".literal":
                self.literals[words[1]] = (FIRST_LITERAL + len(self.literals), tuple(float(w) for w in words[2:6]))
            else:
                self.steps.append((number, line))
                if free:
                    self.free.add(number)

    def given_out(self, inputs):
        """name, step -> register. A name keeps its register from its first step to its last; then the register is free again,
        in that same step already (a step reads before it writes). The fewer a program holds, the more groups of pixels the
        GPU keeps waiting for their textures at once: its 64 registers for pixels are shared among them (2026-12-22: a
        lightmap's program with 11 in place of 7 was a quarter slower, though two steps shorter)"""
        first, last, written = {}, {}, {}
        for n, (_, line) in enumerate(self.steps):
            for half, text in enumerate(self.halves(line)):
                op, rest = text.split(None, 1)
                parts = [part.strip() for part in rest.split(",")]
                for i, part in enumerate(parts[:2] if op.startswith(("tfetch", "texel")) else parts):
                    name = re.match(r"-?\|?(\w+)", part)[1]
                    if name in EXPORTS or name in self.literals or re.fullmatch(r"c\d+", name):
                        continue
                    first.setdefault(name, n)
                    last[name] = n
                    if not i:
                        written.setdefault(name, n)
        where, free_from, highest = dict(inputs), {}, max(list(inputs.values()) + [0])
        for name, register in inputs.items():
            # (a value handed on that no step reads leaves its register free from the start)
            free_from[register] = last.get(name, -1)
        for name in sorted((x for x in first if x not in inputs), key=lambda x: (first[x], x)):
            if written.get(name) != first[name]:
                raise SystemExit("%s: %s is read before anything is written to it" % (self.name, name))
            taken = {where[x] for x in where if x not in inputs and first[x] == first[name]}
            register = next(r for r in range(64) if free_from.get(r, -1) <= first[name] and r not in taken and
                            not any(where.get(x) == r and last[x] == first[name] == written.get(x) for x in first if x != name and x in where))
            where[name] = register
            free_from[register] = last[name] if last[name] > first[name] else first[name] + 1
            highest = max(highest, register)
        return where.__getitem__, highest

    @staticmethod
    def halves(line):
        """the vector half and, after a bar with a space on both sides, the scalar one"""
        return [h.strip() for h in re.split(r"\s\|\s", line, maxsplit=1)]

    def assembled(self, old, inputs, plant=None):
        """(the program's words, registers used, literals). old: the words of the program it replaces, for its texture reads"""
        register, highest = self.given_out(inputs)
        reads = {}
        for rec in xu._decode_program(old, "pixel")[0]:
            if rec.kind == "tfetch":
                reads[rec.raw[0] >> 20 & 31] = list(rec.raw)      # (the texture's slot: the word's bits 20 to 24)
        out, fetched, arithmetic = [], set(), 0
        for number, line in self.steps:
            try:
                halves = self.halves(line)
                op, rest = halves[0].split(None, 1)
                clamp = op.endswith("_sat")
                op = op[:-4] if clamp else op
                parts = [p.strip() for p in rest.split(",")]
                if op == "texel":
                    # (the picture's own point at a column and a row, no filter and no smaller levels: for a copy of the screen or its depth)
                    at, dest = Source(parts[1], register, self.literals), register(parts[0])
                    want = (at.channels + at.channels[-1] * 3)[:3]
                    out.append(("fetch", enc.build_tfetch(src=at.register, src_swizzle=sum(CHANNEL[c] << (2 * i) for i, c in enumerate(want)), dest=dest,
                                                          dest_swizzle=0 | 1 << 3 | 2 << 6 | 3 << 9, fetch_constant_index=int(parts[2][2:]), fetch_valid_only=True,
                                                          unnormalized_coordinates=True, mag_filter=xu.TextureFilter.kPoint, min_filter=xu.TextureFilter.kPoint,
                                                          mip_filter=xu.TextureFilter.kBaseMap, aniso_filter=0, use_computed_lod=False, offset_x=0.5, offset_y=0.5),
                                {at.register}, {dest}, False))
                    continue
                if op.startswith("tfetch"):
                    slot = int(parts[2][2:])
                    d0, d1, d2 = reads[slot]
                    at = Source(parts[1], register, self.literals)
                    want = (at.channels + at.channels[-1] * 3)[:3]
                    dest = register(parts[0])
                    d0 = d0 & ~(0x3F << 5 | 0x3F << 12 | 0x3F << 26) | at.register << 5 | dest << 12 | \
                        sum(CHANNEL[c] << (2 * i) for i, c in enumerate(want)) << 26
                    d1 = d1 & ~0xFFF | (0 | 1 << 3 | 2 << 6 | 3 << 9)
                    out.append(("fetch", (d0, d1, d2), {at.register}, {dest}, False))
                    fetched.add(dest)
                    continue
                k, read, written = {}, set(), set()
                sources = [Source(p, register, self.literals) for p in parts[1:]]
                if plant is not None and arithmetic == plant:
                    sources[0].minus = not sources[0].minus
                arithmetic += 1
                name, _, mask = parts[0].partition(".")
                mask = mask or "xyzw"
                k.update(vector_opcode=VECTOR[op], vector_clamp=clamp, vector_write_mask=sum(1 << CHANNEL[c] for c in mask))
                if op.startswith("kill"):
                    k["vector_write_mask"] = 0
                if name in EXPORTS:
                    k.update(is_export=True, vector_dest=EXPORTS[name])
                else:
                    k["vector_dest"] = register(name)
                    written.add(k["vector_dest"])
                if len(sources) == 1:
                    sources *= 2
                for i, s in enumerate(sources, 1):
                    k.update(s.vector(i))
                    read |= {s.register} if s.temp else set()
                if len(halves) > 1:
                    if len(sources) == 3:
                        raise ValueError("a vector half of three sources leaves no room for a scalar one")
                    k.update(self.scalar(halves[1], register, read, written))
                    # (one bit says for both halves whether they give the program's results or write registers)
                    gives = halves[1].split(None, 1)[1].split(",")[0].partition(".")[0].strip() in EXPORTS
                    if gives != (name in EXPORTS) and not op.startswith("kill"):
                        raise ValueError("one half gives a result and the other writes a register: the console cannot do both in one step")
                out.append(("alu", enc.build_alu(**k), read, written, bool(k.get("is_export"))))
            except (ValueError, KeyError, IndexError, StopIteration) as e:
                raise SystemExit("%s line %d: %s: %s" % (self.name, number, line, e))
        return self.clauses(out), highest + 1, [(r, v) for r, v in sorted(self.literals.values())]

    def scalar(self, text, register, read, written):
        op, rest = text.split(None, 1)
        clamp = op.endswith("_sat")
        op = op[:-4] if clamp else op
        parts = [p.strip() for p in rest.split(",")]
        name, _, mask = parts[0].partition(".")
        sources = [Source(p, register, self.literals) for p in parts[1:]]
        # (of a step that gives the colour both halves go there)
        k = dict(scalar_dest=0 if name == "oC0" else register(name), scalar_write_mask=sum(1 << CHANNEL[c] for c in mask or "xyzw"), scalar_clamp=clamp)
        if name != "oC0":
            written.add(k["scalar_dest"])
        if op in WITH_CONSTANT:
            constant, value = sources
            if constant.temp or not value.temp or constant.minus != value.minus or len(constant.channels) != 1 or len(value.channels) != 1:
                raise ValueError("%s takes a constant's number, then a register's, of one sign" % op)
            if constant.channels == value.channels:
                raise ValueError("the console reads the register for both when their channels are the same (xsdk's docs/HARDWARE.md)")
            both = pair(constant.channels, value.channels)
            k.update(enc.scalar_const_reg_op_kwargs(WITH_CONSTANT[op], value.register, both & 3))
            k["src3_swizzle"] |= both & 0xC0
            k.update(src3_reg=constant.register, src3_negate=constant.minus)
            read.add(value.register)
            return k
        a = sources[0]
        b = sources[1] if len(sources) > 1 else a
        if len(sources) == 1 and len(a.channels) == 2:
            channels = a.channels
        else:
            channels = a.channels + b.channels
        if len(channels) != 2 or (a.register, a.temp, a.minus, a.size) != (b.register, b.temp, b.minus, b.size):
            raise ValueError("a scalar half takes two numbers of one register")
        k.update(scalar_opcode=SCALAR[op], src3_reg=a.register | (0x80 if a.size else 0), src3_is_temp=a.temp, src3_negate=a.minus,
                 src3_swizzle=pair(*channels))
        if a.temp:
            read.add(a.register)
        return k

    @staticmethod
    def clauses(steps):
        """the steps in clauses of at most six, texture reads apart from arithmetic, room for the colour before the first that
        gives any of it (the chip needs it by then; the simulator does not say so); a step that needs what a read brings, or a
        read that needs what arithmetic made, waits for it (serialize)"""
        groups = []
        for step in steps:
            if not groups or groups[-1][0] != step[0] or len(groups[-1][1]) == 6:
                groups.append((step[0], []))
            groups[-1][1].append(step)
        entries = len(groups) + 1
        at = (entries + 1) // 2
        flow, code, waiting, made = [], [], set(), set()
        room_at = next(n for n, (_, group) in enumerate(groups) if any(step[4] for step in group))
        for n, (kind, group) in enumerate(groups):
            sequence = 0
            for i, (_, words, read, written, _) in enumerate(group):
                wait = bool(read & (made if kind == "fetch" else waiting))
                if wait:
                    (made if kind == "fetch" else waiting).clear()
                (waiting if kind == "fetch" else made).update(written)
                sequence |= ((1 if kind == "fetch" else 0) | (2 if wait else 0)) << (2 * i)
                code += words
            if n == room_at:
                flow.append((0, 0xC400))      # (alloc colors)
            flow.append(enc.build_cf_exec(CF.kExecEnd if n == len(groups) - 1 else CF.kExec, address=at, count=len(group), sequence=sequence,
                                          is_predicate_clean=True))
            at += len(group)
        if len(flow) % 2:
            flow.append((0, 0))
        words = []
        for a, b in zip(flow[::2], flow[1::2]):
            words += enc.pack_cf_pair(a, b)
        return words + code


HANDED_ON = ("D0", "D1", "B0", "B1", "T0", "T1", "T2", "T3", "FOG")


def inputs_of(entry):
    """{name: register} of the values handed on: the two colours, the two behind, the texture coordinates, the fog"""
    handed = entry["handed"] & 0x7FFF
    return {name: (shader_build.dense(handed, n) if handed else n) for n, name in enumerate(HANDED_ON) if not handed or handed >> n & 1}


def made(program, entry, plant=None):
    c = container.Container(bytes(entry["blob"]))
    words, registers, literals = program.assembled(list(c.ucode_dwords), inputs_of(entry), plant)
    raw = struct.pack(">%dI" % len(words), *words)
    head = bytearray(c.blob[:c.offset + c.sh_off])
    assert c.offset + c.sh_off + c.sh_size == len(c.blob) and c.unk1[0] == c.sh_size, "a container of another shape"
    struct.pack_into(">I", head, 8, len(raw))
    handed_on = len(inputs_of(entry))
    struct.pack_into(">II", head, c.off_shader + 4, len(raw), c.program_control & ~0x3F00 | (max(registers, handed_on) - 1) << 8)
    return dict(entry, blob=bytes(head) + raw, literals=literals)


def cube_direction(at):
    """the direction, of length one, that a cube map is read in: at is its place on a face, 1 to 2 each way, and the face"""
    across, down, face = 2.0 * (at[0] - 1.5), 2.0 * (at[1] - 1.5), int(at[2] + 0.5)
    d = ((1.0, -down, -across), (-1.0, -down, across), (across, 1.0, down), (across, -1.0, -down), (across, -down, 1.0), (-across, -down, -1.0))[face % 6]
    size = math.sqrt(sum(x * x for x in d))
    return [x / size for x in d]


def same(program, old, new, seed, rounds=40):
    """the largest difference of a colour, in 1/255; ValueError when the pictures differ"""
    chance = random.Random(seed)
    inputs = inputs_of(old)
    # (a flat texture's place has two numbers; what the read's third one names is chance)
    flat = {rec.raw[0] >> 20 & 31 for rec in xu._decode_program(container.Container(bytes(old["blob"])).ucode_dwords, "pixel")[0]
            if rec.kind == "tfetch" and rec.raw[2] >> 14 & 3 == 1}
    worst = 0.0
    for turn in range(rounds):
        lanes = []
        for _ in range(64):
            registers = {}
            for name, r in inputs.items():
                registers[r] = [chance.uniform(-2, 2), chance.uniform(-2, 2), chance.uniform(-1, 1), 1.0 if turn & 1 else chance.uniform(0.3, 3.0)] \
                    if name[0] == "T" else [chance.choice((0.0, 1.0, chance.random(), chance.random())) for _ in range(4)]
                if name in program.one:
                    # (a place in the volume: within it and a little beyond, or nothing is ever lit)
                    registers[r] = [chance.uniform(-0.05, 1.05) for _ in range(3)] + [1.0]
            lanes.append(registers)
        constants = {n: [chance.choice((0.0, 1.0, chance.random(), chance.random(), chance.random())) for _ in range(4)] for n in range(20)}
        constants[20] = [0.0] * 4
        constants.update(program.given)
        for n in program.grey:
            constants[n] = [constants[n][0]] * 3 + [constants[n][3]]
        # textures without jumps: the two programs work the places out by other steps, so their last bits differ
        waves = {slot: [[chance.uniform(-4, 4) for _ in range(3)] + [chance.uniform(0, 6.3)] for _ in range(5)] for slot in range(4)}

        def fetch(slot, at):
            place = [0.0 if x != x else max(min(x, 1e6), -1e6) for x in (list(at) + [0.0] * 3)[:3]]
            if slot in program.direction:
                return [x * 0.5 + 0.5 for x in cube_direction(place)] + [1.0]
            if slot in program.falls:
                far = sum((2.0 * x - 1.0) ** 2 for x in place)
                return [max(sum(k * far ** n for n, k in enumerate(program.falls[slot])), 0.0)] * 4
            if slot in flat:
                place[2] = 0.0
            wave = [math.sin(sum(w[i] * place[i] for i in range(3)) + w[3]) for w in waves[slot]]
            if slot not in program.unit:
                return [min(max(0.5 + 0.8 * x, 0.0), 1.0) for x in wave[:4]]
            # (a direction as its texture holds it; shorter where the filter mixes two)
            size = math.sqrt(sum(x * x for x in wave[:3]) + 1e-9) / min(1.0, 0.85 + 0.3 * abs(wave[4]))
            return [x / size * 0.5 + 0.5 for x in wave[:3]] + [min(max(0.5 + 0.8 * wave[3], 0.0), 1.0)]

        run = lambda e: simulate.run_group(e["blob"], [{n: list(v) for n, v in r.items()} for r in lanes],
                                           {**constants, **{r: list(v) for r, v in e["literals"]}}, texture_fetch=fetch)
        for lane, (a, b) in enumerate(zip(run(old), run(new))):
            channels = program.adds or 4
            clamped = lambda r: [min(max(x, 0.0), 1.0) for x in r.exports[0][:channels]]
            if program.adds:
                # (thrown away: nothing added; a colour under half a step adds nothing either)
                one, two = ([0.0] * channels if r.killed else clamped(r) for r in (a, b))
                apart = max(abs(x - y) for x, y in zip(one, two)) * 255.0
                if a.killed != b.killed and apart < 0.5:
                    continue
            else:
                if a.killed != b.killed:
                    raise ValueError("round %d pixel %d: thrown away %s, was %s" % (turn, lane, b.killed, a.killed))
                if a.killed:
                    continue
                apart = max(abs(x - y) for x, y in zip(clamped(a), clamped(b))) * 255.0
                # (a depth of its own: to a millionth, about a third of the depth buffer's steps at its near end)
                if EXPORTS["oDepth"] in a.exports or EXPORTS["oDepth"] in b.exports:
                    depths = [min(max(r.exports[EXPORTS["oDepth"]][0], 0.0), 1.0) for r in (a, b)]
                    if not abs(depths[0] - depths[1]) <= 1e-6:
                        raise ValueError("round %d pixel %d: depth %r, was %r" % (turn, lane, depths[1], depths[0]))
            if not apart <= 0.6:
                raise ValueError("round %d pixel %d: %s, was %s" % (turn, lane, b.exports.get(0), "nothing" if a.killed else a.exports.get(0)))
            worst = max(worst, apart)
    return worst


def planted(program, old, seed, name):
    """every arithmetic step with a wrong sign, one at a time: the check must find each (or the file says it shows nowhere)"""
    arithmetic = [number for number, line in program.steps if not line.startswith("tfetch")]
    missed = []
    for n, number in enumerate(arithmetic):
        try:
            same(program, old, made(program, old, n), seed, rounds=12)
        except ValueError:
            if number in program.free:
                print("%s: line %d is found, though its file says its sign shows nowhere" % (name, number))
            continue
        if number not in program.free:
            missed.append(number)
    print("%s: %d wrong signs, %s" % (name, len(arithmetic), "NOT FOUND in lines %s" % missed if missed else "all found or marked as free"))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pack")
    ap.add_argument("out")
    ap.add_argument("--of")
    ap.add_argument("--show", action="store_true")
    ap.add_argument("--plants", action="store_true")
    ap.add_argument("--programs", default=str(Path(__file__).resolve().parent / "by_hand"))
    ap.add_argument("--unchecked", action="store_true", help="an experiment: programs that differ go in all the same")
    args = ap.parse_args()
    entries, report = packs.read_pack(args.pack), []
    where = {(e["hash"], e["stage"]): n for n, e in enumerate(entries)}
    count = lambda e: sum(r.kind == "alu" for r in xu._decode_program(container.Container(bytes(e["blob"])).ucode_dwords, "pixel")[0])
    holds = lambda e: (container.Container(bytes(e["blob"])).program_control >> 8 & 0x3F) + 1
    for path in sorted(Path(args.programs).glob("*.txt")):
        program = Program(path)
        if args.of and program.name != args.of:
            continue
        whole = shader_build.variant_fingerprint(int(program.text[2:], 16), program.variant)
        for form, fingerprint in (("whole", whole), ("trimmed", whole ^ shader_build.TRIM_MIX)):
            at = where.get((fingerprint, 1))
            if at is None:
                continue
            if args.plants:
                planted(program, entries[at], fingerprint, "%s, %s" % (program.name, form))
                continue
            new = made(program, entries[at])
            if args.show:
                print("== %s, %s" % (program.name, form))
                print(xu.disassemble(container.Container(new["blob"]).ucode_dwords, "pixel"))
            try:
                worst = same(program, entries[at], new, fingerprint)
            except ValueError as e:
                if not args.unchecked:
                    raise
                print("%s, %s: DIFFERS: %s" % (program.name, form, e))
                worst = 255.0
            report.append("%08x\t%s\t%s\t%d\t%d\t%d\t%d\t%.3f" % (fingerprint, program.name, form, count(entries[at]), count(new),
                                                                      holds(entries[at]), holds(new), worst))
            entries[at] = new
    if args.plants:
        return
    if not report:
        sys.exit("no program written by hand is in the file")
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    shader_build.write_pack(out / "halo_shaders.bin", entries, share=True)
    head = "fingerprint\tprogram\tform\tsteps before\tsteps now\tregisters before\tregisters now\tlargest difference in 1/255"
    (out / "hand.tsv").write_text(head + "\n" + "\n".join(report) + "\n")
    print(head + "\n" + "\n".join(report))
    print("%d of %d entries changed: %s" % (len(report), len(entries), out / "halo_shaders.bin"))


if __name__ == "__main__":
    main()
