#!/usr/bin/env python3
"""Puts shaders that a shader file lacks into it; everything it holds stays as it is, byte for byte (2026-12-23).

    python3 shaders/shader_add.py <halo_shaders.bin> <file with the new ones> <out folder>

For the texts a console asked for that no map's list has (its drive's halo/missing_shaders): compile them by themselves
(shaders/shader_build.py <an empty folder> --listed-only <their folder> --share-code --output <folder>), then add them. A trimmed partner is added only when the
vertex program it goes with is in the file: without one the console draws with the whole pair (xbox360/graphics/xgpu_state.inl). Writes <out folder>/halo_shaders.bin and says
what went in; stops when a shader of the old file would not come out the same, or when there are more than the console has places for."""
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(Path(__file__).resolve().parent))
from shader_build import TRIM_MIX, VERTEX_TRIM_MIX  # noqa: E402

ENTRY = 32


def table(data):
    assert data[:4] == b"HXSH" and struct.unpack_from(">I", data, 4)[0] == 1, "not a shader file"
    return [struct.unpack_from(">8I", data, 12 + ENTRY * i) for i in range(struct.unpack_from(">I", data, 8)[0])]


def held(data, entry):
    """what an entry is: its two marks, its program, its numbers"""
    _, stage, blob, size, literal, count, handed, last = entry
    return stage, handed, last, data[blob:blob + size], data[literal:literal + 20 * count]


def main():
    old, new, out = Path(sys.argv[1]).read_bytes(), Path(sys.argv[2]).read_bytes(), Path(sys.argv[3])
    old_table, new_table = table(old), table(new)
    there = {(e[0], e[1]) for e in old_table}
    # (what the trimmed vertex programs hand on, those that come with the new ones, too: a pair can be new as a whole, as King of the Hill's
    # black quads were, 2026-12-24)
    sets = {e[6] & 0x7FFF for e in old_table + new_table if e[1] == 0 and e[6]}
    add, left = [], 0
    for e in new_table:
        if (e[0], e[1]) in there:
            continue
        if e[6] and e[6] & 0x7FFF not in sets:
            left += 1
            continue
        add.append(e)
    places = int(re.search(r"#define MAXIMUM_SHADERS (\d+)", (ROOT / "xbox360/graphics/xgpu.c").read_text())[1])
    count = len(old_table) + len(add)
    if count > places:
        sys.exit(f"{count} shaders, and the console has {places} places")
    # (the old programs move by whole entries, 32 bytes each, so they keep lying on a multiple of 32)
    moved = ENTRY * len(add)
    rows = [struct.pack(">8I", e[0], e[1], e[2] + moved, e[3], e[4] + moved, *e[5:]) for e in old_table]
    data = bytearray(old[12 + ENTRY * len(old_table):])
    begins = 12 + ENTRY * count
    for e in add:
        while (begins + len(data)) % 32:
            data.append(0)
        blob = begins + len(data)
        data += new[e[2]:e[2] + e[3]]
        while len(data) % 4:
            data.append(0)
        literal = begins + len(data)
        data += new[e[4]:e[4] + 20 * e[5]]
        rows.append(struct.pack(">8I", e[0], e[1], blob, e[3], literal, *e[5:]))
    made = b"HXSH" + struct.pack(">2I", 1, count) + b"".join(rows) + bytes(data)
    made_table = table(made)
    for a, b in zip(old_table, made_table):
        assert a[0] == b[0] and held(old, a) == held(made, b) and b[2] % 32 == 0, f"{a[0]:08x} did not come out the same"
    for a, b in zip(add, made_table[len(old_table):]):
        assert a[0] == b[0] and held(new, a) == held(made, b) and b[2] % 32 == 0, f"{a[0]:08x} went in wrong"
    out.mkdir(parents=True, exist_ok=True)
    (out / "halo_shaders.bin").write_bytes(made)
    whole = sum(1 for e in add if not e[6])
    print(f"{len(old_table)} shaders as they were, {whole} new and {len(add) - whole} trimmed partners ({left} left out: no vertex program for them), {count} of {places} places, "
          f"{len(made)} bytes: {out / 'halo_shaders.bin'}")


if __name__ == "__main__":
    main()
