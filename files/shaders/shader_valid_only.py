#!/usr/bin/env python3
"""Clears FetchValidOnly on the pixel-shader texture fetches whose result feeds another fetch's
coordinates (speed12, 2026-12-04).

xost sets FetchValidOnly (bit 19 of a texture fetch's first word) on every pixel-shader fetch
(libraries/xsdk/xenos-toolchain/xsc/templates.py, "fetch_valid_only": True; xsdk's
src/xsc_lower_sample.c the same), so the pixels that only fill out a quad along a triangle's edge
skip the fetch and keep whatever their register held. A later fetch whose coordinates are worked
out from that result then takes its mip level from those stale values: the fill bench drew pixel
shader b992a59c (a bump map's texel turned into the coordinates of two cube-map fetches) with
another level along triangle edges under the register split 0x00040400, 57,342 pixels of 921,600,
and identical to libxenon's split with the bit cleared on its first fetch. A fetch whose result reaches no other fetch keeps the bit.

The dependence is followed through the disassembly (xost's xdis) in program order: a fetch's
destination register is marked; an ALU instruction reading a marked register marks its destination;
a fetch reading a marked register as its coordinates makes every fetch that marked it lose the bit.
A register written again stays marked (more fetches cleared, never fewer). The walk is in program
order, so it would miss a dependence through a loop's back edge, and it knows only fetches named
tfetch*: a shader with control flow other than exec/exece/alloc/cnop, or with another fetch-like
instruction (getGradients, setTexLOD, getTexLOD, vfetch and the like), is refused with an error
rather than passed unchecked (none of the game's shaders has either, 2026-12-04). No disassembly
is an error too.

Used by shaders/shader_build.py on every pixel shader it compiles. As a tool:
    python3 shaders/shader_valid_only.py <halo_shaders.bin>     counts what it would change, changes nothing
"""
import os
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

XDIS = Path(__file__).resolve().parents[1] / "libraries/xsdk/xenos-toolchain/xdis/xdis.py"
REGISTER = re.compile(r"\br(?:_abs\[)?(\d+)")
SKIP = {"serialize", "cnop", "nop", "exec", "exece", "alloc"}
CONTROL = {"exec", "exece", "alloc", "cnop"}
# (getGradients, the derivatives dFdx/dFdy/fwidth, is followed as an ALU instruction: its result is
# worked out from its source register, as one; the HUD drawn with code uses it, 2026-12-05)
FETCH_LIKE = re.compile(r"^(?:vfetch|setGradients|getTexLOD|setTexLOD|getWeights|getBCF|getCompTexLOD)", re.I)


class Refused(Exception):
    """A shader this tool can't follow safely."""


def dependent_fetch_slots(text):
    """The instruction slots of fetches whose result reaches another fetch's coordinates."""
    slot, marks, flagged = None, {}, set()
    if "-" * 60 not in text or "ucode at" not in text:
        raise Refused("no disassembly from xdis")
    body = text.split("-" * 60, 1)[-1]
    for line in body.split("\n"):
        cf = re.match(r"\s*/\*\s*\d+\.\d+\s*\*/\s*(\S+)", line)
        if cf:   # (control flow: only straight-line kinds)
            if cf.group(1) not in CONTROL:
                raise Refused("control flow %s: a loop or branch is not followed" % cf.group(1))
            continue
        if re.match(r"\s*/\*\s*\d+\.\d+\s*\*/", line):
            continue
        m = re.match(r"\s*/\*\s*(\d+)\s*\*/\s*(.*)", line)
        if m:
            slot, rest = int(m.group(1)), m.group(2)
        elif line.strip().startswith("+"):
            rest = line.strip()[1:]
        else:
            rest = line.strip()
        if not rest or slot is None:
            continue
        op, _, operands = rest.strip().partition(" ")
        if FETCH_LIKE.match(op):
            raise Refused("instruction %s: only tfetch* fetches are followed" % op)
        if op in SKIP or not operands:
            continue
        parts = [p.strip() for p in operands.split(",")]
        dest = REGISTER.match(parts[0])
        sources = set()
        for p in parts[1:]:
            sources |= {int(r) for r in REGISTER.findall(p)}
        reaching = set()
        for r in sources:
            reaching |= marks.get(r, set())
        if op.startswith("tfetch"):
            flagged |= reaching
            if dest:
                marks[int(dest.group(1))] = marks.get(int(dest.group(1)), set()) | reaching | {slot}
        elif dest and reaching:
            marks[int(dest.group(1))] = marks.get(int(dest.group(1)), set()) | reaching
    return flagged


def fix(blob):
    """A pixel shader container with FetchValidOnly cleared where needed: (new blob, fetches changed)."""
    with tempfile.NamedTemporaryFile(suffix=".bin", delete=False) as f:
        f.write(blob)
        name = f.name
    try:
        text = subprocess.run([sys.executable, str(XDIS), name], capture_output=True, text=True).stdout
    finally:
        os.unlink(name)
    slots = dependent_fetch_slots(text)
    if not slots:
        return blob, 0
    m = re.search(r"ucode at 0x([0-9a-f]+)", text)
    if not m:
        return blob, 0
    base, out, changed = int(m.group(1), 16), bytearray(blob), 0
    for slot in sorted(slots):
        at = base + slot * 12
        word = struct.unpack(">I", out[at:at + 4])[0]
        if word & 0x1F != 1 or not word & (1 << 19):   # (a texture fetch with the bit: else leave it)
            continue
        out[at:at + 4] = struct.pack(">I", word & ~(1 << 19))
        changed += 1
    return bytes(out), changed


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    data = Path(sys.argv[1]).read_bytes()
    count = struct.unpack(">I", data[8:12])[0]
    shaders = fetches = 0
    for index in range(count):
        fingerprint, stage, at, size = struct.unpack(">4I", data[12 + index * 32:28 + index * 32])
        if stage != 1:
            continue
        try:
            _, changed = fix(data[at:at + size])
        except Refused as e:
            sys.exit("%08x: refused: %s" % (fingerprint, e))
        if changed:
            shaders += 1
            fetches += changed
            print("%08x: %d fetches" % (fingerprint, changed))
    print("%d pixel shaders, %d fetches would lose FetchValidOnly" % (shaders, fetches))


if __name__ == "__main__":
    main()
