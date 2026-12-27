#!/usr/bin/env python3
"""Gives every pixel program of a shader file as few registers as it needs (2026-12-22).

    build/plot-venv/bin/python shaders/shader_lean.py <halo_shaders.bin> <out folder> [--of <fingerprint>] [--plant <what>]

The GPU has 64 registers for pixel programs (xbox360/graphics/xgpu.c, the split) and shares them among the groups of 64 pixels it
works on at once: a program of 10 leaves room for 6 groups, one of 6 for 10. Most of the game's programs spend their time
waiting for textures, and the more groups wait at the same time, the less the GPU stands still: in Two Betrayals' fight the
hand-written shine of the lights took 2.40 ms with 13 registers and 1.74 with 7 (2026-12-22).

xost, which compiles the programs, never puts what a texture read brings into the register its place came in, and keeps some
values in registers of their own that are done with: the models' programs hold 10 for four reads and 20 steps. Here every
value is followed from the step that writes it to the last one that reads it, a number at a time, and the values are given
registers anew, each the lowest that is free. Nothing else changes: the same steps on the same numbers in the same order. A
register is free again in the very step that reads it last (a step reads before it writes, a texture read too).

A program with a jump, a loop, a predicate or a register by index stays as it is. Every program is run against its old self in
the simulator, all kinds of numbers, and must give the same bits. Writes <out folder>/halo_shaders.bin and lean.tsv.
--plant early | same: a mistake the check must find: a register taken a step too early; two
values of one step in one register."""
import argparse
import collections
import multiprocessing
import random
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(ROOT / "libraries/xsdk/xenos-toolchain"))
import shader_build  # noqa: E402
import shader_simple_pack as packs  # noqa: E402
import xdis.container as container  # noqa: E402
import xdis.simulate as simulate  # noqa: E402
import xdis.xenos_ucode as xu  # noqa: E402

CF, V, S = xu.ControlFlowOpcode, xu.AluVectorOpcode, xu.AluScalarOpcode
EACH = {V.kAdd, V.kMul, V.kMax, V.kMin, V.kSeq, V.kSgt, V.kSge, V.kSne, V.kFrc, V.kTrunc, V.kFloor, V.kMad, V.kCndEq, V.kCndGe, V.kCndGt}
KILLS = {V.kKillEq, V.kKillGt, V.kKillGe, V.kKillNe}
TEXTURE_READ = 1


class Left(Exception):
    """a program that stays as it is, and why"""


class Step:
    """one instruction: which numbers of which registers it reads and writes. reads: {place in the words: (register, mask)}"""
    def __init__(self, at, words, fetch):
        self.at, self.fetch, self.reads, self.writes = at, fetch, {}, {}
        d0, d1, d2 = words
        if fetch:
            read = xu.TextureFetchInstruction(d0, d1, d2)
            if d0 & 31 != TEXTURE_READ or d0 >> 11 & 1 or d0 >> 18 & 1 or d1 >> 31 or d1 >> 29 & 1 or d2 & 1:
                raise Left("a texture read of another kind")
            numbers = (d2 >> 14 & 3) + 1 if d2 >> 14 & 3 < 3 else 3
            swizzle = d0 >> 26 & 63
            self.reads["src"] = (read.src(), sum({1 << (swizzle >> 2 * i & 3) for i in range(min(numbers, 3))}))
            keep = [d1 >> 3 * i & 7 for i in range(4)]
            self.writes["dest"] = (read.dest(), sum(1 << i for i in range(4) if keep[i] != 7))
            return
        op = xu.AluInstruction(d0, d1, d2)
        if op.is_predicated() or op.is_vector_dest_relative() or (op.is_scalar_dest_relative() and not op.is_export()):
            raise Left("a predicate or a register by index")
        if op.scalar_opcode().name.startswith(("kSetp", "kMaxAs")) or op.vector_opcode().name.startswith(("kSetp", "kMaxA")):
            raise Left("a predicate or an index is set")
        vector, scalar = op.vector_opcode(), op.scalar_opcode()
        vmask, smask = op.GetVectorOpResultWriteMask(), op.GetScalarOpResultWriteMask()
        if op.is_export():
            vmask |= op.GetConstant1WriteMask()
        else:
            if vmask:
                self.writes["vector"] = (op.vector_dest(), vmask)
            if smask:
                self.writes["scalar"] = (op.scalar_dest(), smask)
        many = xu.kAluVectorOpcodeInfos[int(vector)][1] if vmask or vector in KILLS else 0
        for i in (1, 2, 3):
            if not op.src_is_temp(i) or (i == 3 and op.scalar_with_constant()):
                continue
            if op.is_src_temp_relative(op.src_reg(i)):
                raise Left("a register by index")
            wanted = set()
            if i <= many:
                wanted = {c for c in range(4) if vmask >> c & 1} if vector in EACH else {0, 1, 2} if vector == V.kDp3 else \
                    ({0} if i == 3 else {0, 1}) if vector == V.kDp2Add else set(range(4))
            if i == 3 and scalar != S.kRetainPrev:
                _, operands, two = xu.kAluScalarOpcodeInfos[int(scalar)]
                wanted |= ({3, 0} if two else {3}) if operands else set()
            swizzle = op.src_swizzle(i)
            self.reads["src%d" % i] = (op.src_reg(i) & 63, sum({1 << op.GetSwizzledComponentIndex(swizzle, c) for c in wanted}))
        if op.scalar_with_constant():
            self.reads["constant's"] = (op.scalar_const_reg_op_src_temp_reg(), 1 << op.GetSwizzledComponentIndex(op.src_swizzle(3), 0))

    def rewrite(self, words, register):
        """the words with every register taken from register[place]"""
        d0, d1, d2 = words[self.at:self.at + 3]
        put = lambda word, low, value: word & ~(63 << low) | value << low
        for place, r in register.items():
            if place == "src":
                d0 = put(d0, 5, r)
            elif place == "dest":
                d0 = put(d0, 12, r)
            elif place == "vector":
                d0 = put(d0, 0, r)
            elif place == "scalar":
                d0 = put(d0, 8, r)
            elif place == "constant's":
                # (its number is spread: the operation's lowest bit, the bit that says "a register", four of the swizzle's)
                d0 = d0 & ~(1 << 26) | (r & 1) << 26
                d2 = d2 & ~(1 << 29) | (r >> 1 & 1) << 29
                d1 = d1 & ~0x3C | r & 0x3C
            else:
                d2 = put(d2, {"src1": 16, "src2": 8, "src3": 0}[place], r)
        words[self.at:self.at + 3] = [d0, d1, d2]


def steps_of(words):
    """the instructions in the order they run"""
    steps, at, ends = [], 0, None
    while ends is None:
        a, b = (words[at], words[at + 1] & 0xFFFF), ((words[at + 1] >> 16) | (words[at + 2] & 0xFFFF) << 16, words[at + 2] >> 16)
        for d0, d1 in (a, b):
            opcode = CF(d1 >> 12)
            if opcode in (CF.kExec, CF.kExecEnd):
                for i in range(d0 >> 12 & 7):
                    place = 3 * ((d0 & 0xFFF) + i)
                    steps.append(Step(place, words[place:place + 3], bool(d0 >> (16 + 2 * i) & 1)))
                if opcode == CF.kExecEnd:
                    ends = True
                    break
            elif opcode not in (CF.kNop, CF.kAlloc):
                raise Left("a clause of another kind: %s" % opcode.name)
        at += 3
    return steps


def leaner(words, handed_on, plant=None):
    """(the words with registers given out anew, how many). handed_on: how many registers come in filled"""
    words = list(words)
    steps = steps_of(words)
    # which numbers are still wanted after each step
    wanted = collections.defaultdict(int)
    after = [None] * len(steps)
    for n in range(len(steps) - 1, -1, -1):
        after[n] = dict(wanted)
        for r, mask in steps[n].writes.values():
            wanted[r] &= ~mask
        for r, mask in steps[n].reads.values():
            wanted[r] |= mask
    if any(mask for r, mask in wanted.items() if r >= handed_on):
        raise Left("a register is read before anything is in it")
    # the values: [register it was in, first step, last step]; where each step's places belong
    values = [[r, -1, -1] for r in range(handed_on)]
    now = {r: r for r in range(handed_on)}
    belongs = []
    for n, step in enumerate(steps):
        places = {}
        for place, (r, mask) in step.reads.items():
            places[place] = now[r] if mask else None
            if mask:
                values[now[r]][2] = n
        fresh = {}
        for place, (r, mask) in step.writes.items():
            others = after[n].get(r, 0) & ~sum({m for q, m in step.writes.values() if q == r})
            if r not in fresh:
                if r in now and others:
                    fresh[r] = now[r]           # (some of it is still wanted: the same value goes on)
                else:
                    values.append([r, n, n])
                    fresh[r] = len(values) - 1
            places[place] = fresh[r]
            values[fresh[r]][2] = max(values[fresh[r]][2], n)
        now.update(fresh)
        belongs.append(places)
    given, busy = {}, {}
    for v in sorted(range(len(values)), key=lambda v: (values[v][1], v)):
        r, first, last = values[v]
        if first < 0:
            given[v] = r
            busy[r] = (last, v)
            continue
        slack = 1 if plant == "early" else 0
        begun = lambda q: values[busy[q][1]][1]
        free = lambda q: q not in busy or busy[q][0] - slack <= first and begun(q) < first or plant == "same" and begun(q) == first
        given[v] = next(q for q in range(64) if free(q))
        busy[given[v]] = (last, v)
    most = max([0, handed_on - 1] + [given[v] for v in given]) + 1
    for step, places in zip(steps, belongs):
        # (a source nobody uses names a register all the same: the first)
        step.rewrite(words, {place: 0 if v is None else given[v] for place, v in places.items()})
    return words, most


def handed_on_of(entry):
    handed = entry["handed"] & 0x7FFF
    return bin(handed).count("1") if entry["handed"] else 9


def same(old, new, handed_on, seed, rounds=6):
    """whether both programs give the same bits, on pixels of all kinds"""
    chance = random.Random(seed)
    number = lambda: chance.choice((0.0, 1.0, -1.0, chance.random(), chance.uniform(-2, 2), chance.uniform(-1, 1), chance.uniform(-8, 8)))
    for _ in range(rounds):
        lanes = [{r: [number() for _ in range(4)] for r in range(handed_on)} for _ in range(8)]
        constants = {n: [chance.random() for _ in range(4)] for n in range(64)}
        salt = chance.getrandbits(30)

        def fetch(slot, at):
            key = random.Random(hash((salt, slot, *(0.0 if x != x else x for x in list(at)[:3]))))
            return [key.random() for _ in range(4)]

        run = lambda e: simulate.run_group(e["blob"], [{n: list(v) for n, v in r.items()} for r in lanes],
                                           {**constants, **{r: list(v) for r, v in e["literals"]}}, texture_fetch=fetch)
        for a, b in zip(run(old), run(new)):
            bits = lambda r: (r.killed, {k: struct.pack(">4f", *v) for k, v in r.exports.items()})
            if bits(a) != bits(b):
                return False
    return True


def one(job):
    """(position, the new blob or None, registers before, now, a word)"""
    at, entry, plant = job
    c = container.Container(bytes(entry["blob"]))
    before = (c.program_control >> 8 & 0x3F) + 1
    handed_on = handed_on_of(entry)
    try:
        words, now = leaner(c.ucode_dwords, handed_on, plant)
    except Left as e:
        return at, None, before, before, "left: %s" % e
    if now >= before and not plant:
        return at, None, before, before, "as few already"
    raw = struct.pack(">%dI" % len(words), *words)
    head = bytearray(c.blob[:c.offset + c.sh_off])
    struct.pack_into(">I", head, c.off_shader + 8, c.program_control & ~0x3F00 | (now - 1) << 8)
    new = dict(entry, blob=bytes(head) + raw + c.blob[c.offset + c.sh_off + c.sh_size:])
    if not same(entry, new, handed_on, entry["hash"]):
        return at, None, before, now, "DIFFERS"
    return at, new["blob"], before, now, "the same bits"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pack")
    ap.add_argument("out")
    ap.add_argument("--of")
    ap.add_argument("--plant", choices=("early", "same"))
    args = ap.parse_args()
    entries = packs.read_pack(args.pack)
    jobs, twins = [], collections.defaultdict(list)
    for at, e in enumerate(entries):
        if e["stage"] != 1 or (args.of and "%08x" % e["hash"] != args.of):
            continue
        key = (bytes(e["blob"]), tuple(e["literals"]), e["handed"])
        if key not in twins:
            jobs.append((at, e, args.plant))
        twins[key].append(at)
    with multiprocessing.Pool() as pool:
        results = pool.map(one, jobs, chunksize=8)
    words, saved, lines = collections.Counter(), collections.Counter(), []
    for at, blob, before, now, word in results:
        e = entries[at]
        words[word.split(":")[0]] += 1
        lines.append("%08x\t%x\t%d\t%d\t%s" % (e["hash"], e["handed"], before, now, word))
        if blob:
            saved[(before, now)] += 1
            for twin in twins[(bytes(e["blob"]), tuple(e["literals"]), e["handed"])]:
                entries[twin] = dict(entries[twin], blob=blob)
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    shader_build.write_pack(out / "halo_shaders.bin", entries, share=True)
    (out / "lean.tsv").write_text("fingerprint\thanded on\tregisters before\tnow\t\n" + "\n".join(lines) + "\n")
    print("%d different pixel programs: %s" % (len(results), ", ".join("%d %s" % (n, w) for w, n in words.most_common())))
    print("registers: %s" % ", ".join("%d to %d: %d" % (b, n, k) for (b, n), k in sorted(saved.items(), key=lambda x: -x[1])[:24]))
    print(out / "halo_shaders.bin")
    sys.exit(1 if words["DIFFERS"] else 0)


if __name__ == "__main__":
    main()
