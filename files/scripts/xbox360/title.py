#!/usr/bin/env python3
"""title.py: what Aurora and the dashboard show of the program: its name and its picture, a PNG of 64 by 64. The kit's elf2xex.py puts the name alone into the program file, in the small room beside its first header; a picture does not
fit there. So the same little database, with both in it, goes along as data of the program, and the file's head points to it.

    title.py database <name> <picture.png> <out.c>                              the database, as an array of the program's
    title.py pack <the kit's tools> <title id> <name> <symbols> <program> <out.xex>   the kit's elf2xex.py, with the head pointing to that array (<symbols>: nm's lines of the linked program)
    title.py --test <the kit's tools>                                           a database made and read again, as Xenia reads one (src/xenia/kernel/util/xdbf_utils.cc)"""
import re
import struct
import sys
from pathlib import Path

METADATA, PICTURES, STRINGS, TITLE, ENGLISH = 1, 2, 3, 0x8000, 1
ARRAY = "halo_title_database"


def database(name, picture):
    """an XDBF: a head, three entries (what it holds, the picture, the words), the free room's, then their bytes"""
    if picture[:8] != b"\x89PNG\r\n\x1a\n" or struct.unpack(">II", picture[16:24]) != (64, 64):
        sys.exit("title.py: the picture has to be a PNG of 64 by 64")
    text = name.encode()
    strings = struct.pack(">HH", TITLE, len(text)) + text
    parts = [(METADATA, 0x58535443, struct.pack(">4sIII", b"XSTC", 1, 4, ENGLISH)), (PICTURES, TITLE, picture),
             (STRINGS, ENGLISH, struct.pack(">4sIIH", b"XSTR", 1, 2 + len(strings), 1) + strings)]
    entries, content = b"", b""
    for section, number, data in parts:
        entries += struct.pack(">HQII", section, number, len(content), len(data))
        content += data + bytes(-len(data) % 4)
    free = struct.pack(">II", len(content), 0xFFFFFFFF - len(content))
    return struct.pack(">4sIIIII", b"XDBF", 0x10000, len(parts), len(parts), 1, 1) + entries + free + content


def read(data):
    """{(section, number): bytes}, as whoever shows it reads it"""
    magic, _version, room, used, free, _ = struct.unpack(">4sIIIII", data[:24])
    assert magic == b"XDBF"
    start = 24 + room * 18 + free * 8
    return {(s, n): data[start + at:start + at + length] for s, n, at, length in (struct.unpack(">HQII", data[24 + i * 18:42 + i * 18]) for i in range(used))}


def main(words):
    if words[:1] == ["database"] and len(words) == 4:
        data = database(words[1], Path(words[2]).read_bytes())
        rows = "\n".join("\t" + " ".join(f"0x{b:02x}," for b in data[i:i + 24]) for i in range(0, len(data), 24))
        Path(words[3]).write_text(f"/* made by scripts/xbox360/title.py: do not edit */\n__attribute__((used, aligned(16))) const unsigned char {ARRAY}[{len(data)}] = {{\n{rows}\n}};\n")
        print(f"title: {words[1]!r} and a picture of {Path(words[2]).stat().st_size} bytes: {len(data)} bytes")
        return 0
    if words[:1] == ["pack"] and len(words) == 7:
        kit, number, name, symbols, program, out = words[1:]
        sys.path.insert(0, kit)
        import elf2xex
        at = re.search(rf"^([0-9a-f]+) \w {ARRAY}$", Path(symbols).read_text(), re.M)
        if not at:
            sys.exit(f"title.py: no {ARRAY} in {symbols}")
        address, whole = int(at[1], 16), []

        def pointed(image, _headers_end, title_id, _name):
            place = address - elf2xex.IMAGE_BASE
            _, _, room, _, free, _ = struct.unpack(">4sIIIII", image[place:place + 24])
            last = max(range(room), key=lambda i: struct.unpack(">I", image[place + 24 + i * 18 + 10:place + 24 + i * 18 + 14])[0])
            offset, length = struct.unpack(">II", image[place + 24 + last * 18 + 10:place + 24 + last * 18 + 18])
            size = 24 + room * 18 + free * 8 + offset + length
            whole.append(bytes(image[place:place + size]))
            return struct.pack(">I8sII", 4 + 16, f"{title_id:08X}".encode(), address, size)
        elf2xex.add_title_name = pointed
        sys.argv = ["elf2xex.py", "--title-id", number, "--title-name", name, program, out]
        elf2xex.main()
        found = read(whole[0])
        if name.encode() not in found[STRINGS, ENGLISH] or found[PICTURES, TITLE][:4] != b"\x89PNG":
            sys.exit("title.py: the name or the picture is not where the file's head points")
        return 0
    if words[:1] == ["--test"]:
        picture = (Path(__file__).parent / "icon.png").read_bytes()
        found = read(database("Halo 360 FPS", picture))
        good = found[PICTURES, TITLE] == picture and found[STRINGS, ENGLISH].endswith(b"Halo 360 FPS") and found[METADATA, 0x58535443][:4] == b"XSTC"
        print("title test:", "PASS" if good else "FAIL")
        return 0 if good else 1
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
