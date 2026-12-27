"""What a vertex program's reads get out of memory, for xsdk's simulator (2026-12-22): shader_pair.py runs its programs with it, and that test the console's own.
A format's components, and where they lie in a word, are written down here after Xenia's description (xdis/xenos_ucode.py's formats)."""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "libraries/xsdk/xenos-toolchain"))
import xdis.container as container  # noqa: E402


def signed(value, bits):
    return value - (1 << bits) if value >> (bits - 1) else value


def fraction(value, bits):
    return max(-1.0, signed(value, bits) / ((1 << (bits - 1)) - 1))


def read(memory, fetch, index):
    """what the GPU's fetch reads: a format's components begin at the lowest bits of its first word"""
    at = 4 * (int(index) * fetch.stride() + fetch.offset())
    words = [struct.unpack(">I", memory[at + 4 * i:at + 4 * i + 4].ljust(4, b"\xAA"))[0] for i in range(4)]
    kind, part = fetch.data_format(), []
    whole = words[0] | words[1] << 32
    fields = {6: (8, 8, 8, 8), 16: (11, 11, 10), 25: (16, 16), 26: (16, 16, 16, 16)}.get(kind)
    if fields:
        shift = 0
        for bits in fields:
            v = whole >> shift & ((1 << bits) - 1)
            shift += bits
            if fetch.is_normalized():
                part.append(fraction(v, bits) if fetch.is_signed() else v / ((1 << bits) - 1))
            else:
                part.append(float(signed(v, bits) if fetch.is_signed() else v))
    else:
        part = [struct.unpack(">f", struct.pack(">I", w))[0] for w in words[:{36: 1, 37: 2, 57: 3, 38: 4}[kind]]]
    # (what the format does not have must not be asked for: a number that shows)
    return part + [12345.0] * (4 - len(part))


def fetches_of(blob):
    """[(the fetch's first word's place in the blob, the input it reads)], as xbox360/graphics/xgpu_shaders.inl finds them"""
    c = container.Container(blob)
    at = c.off_shader + 16 + 8
    skip, count = struct.unpack(">2I", blob[at:at + 8])
    out = []
    for i in range(count):
        patch, = struct.unpack(">I", blob[at + 8 + skip * 8 + 4 * i:at + 12 + skip * 8 + 4 * i])
        usage, number = patch >> 12 & 15, patch >> 16 & 15
        location = {0: 0, 5: number + 2, 10: 1}.get(usage)
        out.append((c.offset + c.sh_off + (patch & 0xFFF) * 12, location, usage))
    return out
