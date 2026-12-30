#!/usr/bin/env python3
"""nxeart.py: the game's pictures in Aurora. A program (.xex) holds a name and an icon, but no cover. Aurora looks for a file named nxeart beside the program of a game that it finds for the first time, and takes the pictures below out
of it. The file is a package of the Xbox's own form (STFS, https://free60.org/System-Software/Formats/STFS/). Its head names the game, too, so the name, the number and the icon are read off the program that it lies beside.

    nxeart.py <default.xex> <the folder of the pictures> <nxeart>       the folder is images/aurora
    nxeart.py --test                                                    packages made and read again; and what must not go into one"""
import hashlib
import struct
import sys
from pathlib import Path

import title

# the names that Aurora asks for, no other: the picture that each is in images/aurora, and its size. A JPEG may have a PNG's name: Aurora goes by how a picture begins
PICTURES = {
    "nxecover.jpg": ("cover-aurora.jpg", (900, 600)),       # the whole case: back, spine and front beside one another (images/cover.png, made that small, its front lighter: a console shows a cover darker than the file)
    "nxebg.jpg": ("background.jpg", (1280, 720)),
    "nxebanner.png": ("banner.jpg", (420, 95)),
    "nxess1.jpg": ("screenshot1.jpg", (1000, 562)),
    "nxess2.jpg": ("screenshot2.jpg", (1000, 562)),
}
HEAD, BLOCK, GROUP, END = 0xB000, 0x1000, 170, 0xFFFFFF     # (a table of sums is for 170 blocks)


def program(data):
    """the number, the name and the icon of a program, as link.sh and title.py have put them there"""
    if data[:4] != b"XEX2" or b"XDBF" not in data:
        sys.exit("nxeart.py: this is no program with a name and an icon")
    heads = dict(struct.unpack(">II", data[24 + i * 8:32 + i * 8]) for i in range(struct.unpack(">I", data[20:24])[0]))
    number = struct.unpack(">I", data[heads[0x40006] + 12:heads[0x40006] + 16])[0]
    found = title.read(data[data.index(b"XDBF"):])
    words = found[title.STRINGS, title.ENGLISH]
    return number, words[18:18 + struct.unpack(">H", words[16:18])[0]].decode(), found[title.PICTURES, title.TITLE]


def size_of(jpeg):
    """(width, height) of a plain JPEG; None for any other file, a progressive JPEG too, which Aurora has not been tried with"""
    at = 2
    while jpeg[:2] == b"\xff\xd8" and at + 9 < len(jpeg) and jpeg[at] == 0xFF:
        kind, length = struct.unpack(">BH", jpeg[at + 1:at + 4])
        if kind in (0xC0, 0xC1):
            return struct.unpack(">HH", jpeg[at + 5:at + 9])[::-1]
        if kind in (0xC2, 0xDA):
            return None
        at += 2 + length
    return None


# Behind the head lie blocks of 4 KB. Before each 170 of the data's stands the table of their sums; and when there is more than one table, their own sums stand in one more, behind the first 170
def block_at(n):
    return HEAD + BLOCK * (n + n // GROUP + 1 + (n >= GROUP))


def table_at(group):
    return HEAD + BLOCK * (group * (GROUP + 1) + (group > 0))


TOP = HEAD + BLOCK * (GROUP + 1)


def sum_of(block):
    return hashlib.sha1(block).digest()


def package(number, name, icon, files):
    """the package: its head, then the list of the files and the files, with the sum of each block. Laid out as in the one that Aurora brings along for itself, and a larger one as in the Xbox's own updates"""
    entries, blocks, following = b"", [b""], [END]
    for file, data in files.items():
        pieces = [data[i:i + BLOCK].ljust(BLOCK, b"\0") for i in range(0, len(data), BLOCK)]
        count, first = len(pieces).to_bytes(3, "little"), len(blocks)
        entries += file.encode().ljust(40, b"\0") + bytes([0x40 | len(file)]) + count + count + first.to_bytes(3, "little") + struct.pack(">HIII", 0xFFFF, len(data), 0x2D6F0020, 0x2D6F0020)
        blocks += pieces
        following += [*range(first + 1, first + len(pieces)), END]
    blocks[0] = entries.ljust(BLOCK, b"\0")
    if len(blocks) > GROUP * GROUP or len(icon) > 0x3D00:
        sys.exit(f"nxeart.py: too much for one package: {len(blocks)} blocks, an icon of {len(icon)} bytes")
    sums = [sum_of(block) + struct.pack(">I", 0x80000000 | n) for block, n in zip(blocks, following)]
    tables = [b"".join(sums[i:i + GROUP]).ljust(BLOCK, b"\0") for i in range(0, len(sums), GROUP)]
    laid = bytearray(block_at(len(blocks) - 1) + BLOCK)
    for n, block in enumerate(blocks):
        laid[block_at(n):block_at(n) + BLOCK] = block
    for group, table in enumerate(tables):
        laid[table_at(group):table_at(group) + BLOCK] = table
    top = tables[0]
    if len(tables) > 1:
        top = b"".join(sum_of(table) + bytes(4) for table in tables).ljust(BLOCK, b"\0")
        laid[TOP:TOP + BLOCK] = top
    for at, what in {
        0: b"LIVE",
        0x22C: b"\xff" * 8,                                     # for every console and every player
        0x340: struct.pack(">IIIQ", 0xAD0E, 0x30000, 2, len(laid) - HEAD),     # the head's own length, the kind (a game's pictures), the head's form, how much follows
        0x360: struct.pack(">I", number),
        0x379: b"\x24\0\x01\x01\0\0\0\0" + sum_of(top) + struct.pack(">I", len(blocks)),
        0x411: "nxeart".encode("utf-16-be"),
        0xD11: "New Xbox Experience Game Assets".encode("utf-16-be"),
        0x1691: name.encode("utf-16-be"),
        0x1711: b"\xc0" + struct.pack(">II", len(icon), len(icon)) + icon,
        0x571A: icon,
    }.items():
        laid[at:at + len(what)] = what
    laid[0x32C:0x340] = sum_of(laid[0x344:HEAD])     # (the maker's signature before it stays empty: a console that runs our program asks for none)
    return bytes(laid)


def read(data):
    """(number, name, icon, {file: bytes}) of a package, each of its sums looked at"""
    def right(at, wanted, length=BLOCK):
        if sum_of(data[at:at + length]) != wanted:
            sys.exit("nxeart.py: a sum in the package is wrong")
        return data[at:at + length]
    right(0x344, data[0x32C:0x340], HEAD - 0x344)
    count = struct.unpack(">I", data[0x395:0x399])[0]
    if count > GROUP:
        top = right(TOP, data[0x381:0x395])
        tables = [right(table_at(i), top[i * 24:i * 24 + 20]) for i in range(-(-count // GROUP))]
    else:
        tables = [right(table_at(0), data[0x381:0x395])]
    sums = b"".join(table[:GROUP * 24] for table in tables)
    block = lambda n: right(block_at(n), sums[n * 24:n * 24 + 20])
    files, entries = {}, block(0)
    for entry in (entries[i:i + 64] for i in range(0, BLOCK, 64)):
        if entry[40]:
            n, whole = int.from_bytes(entry[47:50], "little"), b""
            while n != END:
                whole, n = whole + block(n), int.from_bytes(sums[n * 24 + 21:n * 24 + 24], "big")
            files[entry[:entry[40] & 63].decode()] = whole[:struct.unpack(">I", entry[52:56])[0]]
    return struct.unpack(">I", data[0x360:0x364])[0], data[0x1691:0x1711].decode("utf-16-be").rstrip("\0"), data[0x171A:0x171A + struct.unpack(">I", data[0x1712:0x1716])[0]], files


def pictures(folder):
    """{Aurora's name: bytes} of the pictures in a folder: each has to be there, a plain JPEG of its size"""
    found = {}
    for asked, (name, size) in PICTURES.items():
        file = Path(folder) / name
        if not file.is_file():
            sys.exit(f"nxeart.py: {name} is not in {folder}")
        found[asked] = file.read_bytes()
        if size_of(found[asked]) != size:
            sys.exit(f"nxeart.py: {name} has to be a plain JPEG (not a progressive one) of {size[0]} by {size[1]}")
    return found


def made(game, folder):
    whole = (*program(game), pictures(folder))
    data = package(*whole)
    if read(data) != whole:
        sys.exit("nxeart.py: the package does not read back as it was made")
    return data


def refused(what, *given):
    try:
        what(*given)
    except SystemExit:
        return True
    return False


def test():
    import tempfile
    here = Path(__file__).resolve().parent
    folder, icon = here.parent.parent / "images/aurora", (here / "icon.png").read_bytes()
    game = b"XEX2" + bytes(16) + struct.pack(">III", 1, 0x40006, 32) + struct.pack(">IIII", 0, 0, 0, 0x48414C46) + title.database("Halo 360 FPS", icon)
    whole, cover = made(game, folder), (folder / "cover-aurora.jpg").read_bytes()

    def back(files):
        return read(package(1, "x", icon, files))[3] == files

    def broken(at):
        spoiled = bytearray(whole)
        spoiled[at] ^= 1
        return bytes(spoiled)

    def with_another(name, data):
        """a folder with all the pictures but for one, which is another or is not there"""
        with tempfile.TemporaryDirectory() as other:
            for file, _ in PICTURES.values():
                there = data if file == name else (folder / file).read_bytes()
                if there is not None:
                    (Path(other) / file).write_bytes(there)
            made(game, other)

    good = {
        "the game's number, name, icon and all its pictures come out as they went in": read(whole) == (0x48414C46, "Halo 360 FPS", icon, {asked: (folder / name).read_bytes() for asked, (name, _) in PICTURES.items()}),
        "several files, one of a single byte and one that fills its blocks": back({"a": b"1", "b": bytes(2 * BLOCK), "c": cover}),
        "169, 170 and 171 blocks, where the second table begins, and more than two tables": all(back({"a": bytes([n % 251]) * (BLOCK * (n - 1))}) for n in (169, 170, 171, 340, 341, 600)),
        "a damaged package is told: a block, a table of sums, the table of the tables, the head": all(refused(read, broken(at)) for at in (block_at(5), block_at(200), table_at(0), table_at(1), TOP, 0x360)),
        "a picture that is missing is told, whichever it is": all(refused(with_another, name, None) for name, _ in PICTURES.values()),
        "a picture of another size is refused": refused(with_another, "background.jpg", cover) and refused(with_another, "cover-aurora.jpg", cover.replace(struct.pack(">HH", 600, 900), struct.pack(">HH", 601, 900), 1)),
        "a picture that is no JPEG is refused": refused(with_another, "banner.jpg", icon),
        "a file that is no program is refused": refused(made, b"XEX2" + bytes(64), folder),
    }
    for what, right in good.items():
        print("  ok   " if right else "  FAIL ", what)
    print("nxeart test:", "PASS" if all(good.values()) else "FAIL")
    return 0 if all(good.values()) else 1


def main(words):
    if words == ["--test"]:
        return test()
    if len(words) != 3:
        print(__doc__)
        return 2
    data = made(Path(words[0]).read_bytes(), words[1])
    Path(words[2]).write_bytes(data)
    print(f"nxeart: {len(PICTURES)} pictures of {read(data)[1]} for Aurora, {len(data)} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
