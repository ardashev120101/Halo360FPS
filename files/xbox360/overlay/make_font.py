#!/usr/bin/env python3
"""Makes the system layer's font sheet as a C header that goes into the program (src/sys_font.c includes it).

  ../build/plot-venv/bin/python tools/make_font.py build/sys_font_data.h     (from system/; Pillow and numpy)

The method is the launcher's: every letter is kept as
distances to its edge (128 on the edge, higher inside, SPREAD pixels either way), so the same letters are sharp at
every size. The sheet also holds a disc, kept the same way, for rounded corners and solid fills. The sheet is
stored with its runs of zeros packed (a 0 then the run's length), as the launcher's program size is tight
(1,048,576 bytes at most).

The font: Overpass, weight 750 (game/assets/fonts/Overpass-750.ttf, SIL Open Font
License 1.1), the one the launcher and the game's small text use. The mockup's font (Segoe UI / Avenir Next) is
lighter; a lighter open font would have to be fetched ."""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
FONT = os.path.join(HERE, "..", "..", "game", "assets", "fonts", "Overpass-750.ttf")
CODES = list(range(32, 127)) + [0x2013, 0x2019, 0x2026]
EM = 24
SPREAD = 4
DISC = 16
FINE = 8
SHEET_WIDTH = 512


def distances(inside, width, height):
    reach = SPREAD * FINE
    padded = np.pad(inside, reach)
    rows = np.arange(height) * FINE + FINE // 2 + reach
    columns = np.arange(width) * FINE + FINE // 2 + reach
    here = padded[np.ix_(rows, columns)]
    nearest = np.full((height, width), float(reach))
    steps = [(dy, dx) for dy in range(-reach, reach + 1) for dx in range(-reach, reach + 1)
             if 0 < dy * dy + dx * dx <= reach * reach]
    for dy, dx in steps:
        other = padded[np.ix_(rows + dy, columns + dx)] != here
        away = (dy * dy + dx * dx) ** 0.5 - 0.5
        nearest = np.where(other & (nearest > away), away, nearest)
    signed = np.where(here, nearest, -nearest) / FINE
    return np.clip(np.round(128 + signed / SPREAD * 127), 0, 255).astype(np.uint8)


def letter(font, code):
    advance = font.getlength(chr(code)) / FINE
    left, top, right, bottom = font.getbbox(chr(code), anchor="ls")
    if right <= left or bottom <= top:
        return None, 0, 0, advance
    x0, y0 = left // FINE - SPREAD, top // FINE - SPREAD
    width, height = -(-right // FINE) + SPREAD - x0, -(-bottom // FINE) + SPREAD - y0
    picture = Image.new("L", (width * FINE, height * FINE))
    ImageDraw.Draw(picture).text((-x0 * FINE, -y0 * FINE), chr(code), font=font, fill=255, anchor="ls")
    return distances(np.asarray(picture) > 127, width, height), x0, y0, advance


def disc():
    side = 2 * (DISC + SPREAD)
    middle = side * FINE / 2 - 0.5
    y, x = np.mgrid[0:side * FINE, 0:side * FINE]
    return distances((x - middle) ** 2 + (y - middle) ** 2 < (DISC * FINE) ** 2, side, side)


def pack(cells):
    places, x, y, row = {}, 0, 0, 0
    for name, cell in sorted(cells.items(), key=lambda item: (-item[1].shape[0], item[0])):
        height, width = cell.shape
        if x + width > SHEET_WIDTH:
            x, y, row = 0, y + row, 0
        places[name] = (x, y)
        x, row = x + width, max(row, height)
    sheet = np.zeros((-(-(y + row) // 32) * 32, SHEET_WIDTH), np.uint8)
    for name, cell in cells.items():
        x, y = places[name]
        sheet[y:y + cell.shape[0], x:x + cell.shape[1]] = cell
    return sheet, places


def packed(data):
    """Runs of zeros as 0 and the run's length (1 to 255); every other byte as it is."""
    out, index = bytearray(), 0
    while index < len(data):
        if data[index]:
            out.append(data[index])
            index += 1
            continue
        run = 1
        while index + run < len(data) and not data[index + run] and run < 255:
            run += 1
        out += bytes((0, run))
        index += run
    return out


def main():
    font = ImageFont.truetype(FONT, EM * FINE, layout_engine=ImageFont.Layout.BASIC)
    letters = {code: letter(font, code) for code in CODES}
    cells = {code: entry[0] for code, entry in letters.items() if entry[0] is not None}
    cells[0] = disc()
    sheet, places = pack(cells)
    lines = ["/* made by xbox360/overlay/make_font.py: do not edit. The letters are Overpass (weight 750),",
             "   Copyright 2021 The Overpass Project Authors, SIL Open Font License 1.1. */",
             "#define SYS_FONT_EM %d" % EM, "#define SYS_FONT_SPREAD %d" % SPREAD,
             "#define SYS_FONT_CAPITAL %d" % round(-font.getbbox("H", anchor="ls")[1] / FINE),
             "#define SYS_FONT_DISC_RADIUS %d" % DISC,
             "#define SYS_FONT_DISC_X %d" % (places[0][0] + DISC + SPREAD),
             "#define SYS_FONT_DISC_Y %d" % (places[0][1] + DISC + SPREAD),
             "#define SYS_FONT_SHEET_WIDTH %d" % sheet.shape[1], "#define SYS_FONT_SHEET_HEIGHT %d" % sheet.shape[0],
             "/* by code: x, y, width, height on the sheet; from the pen; how far the pen goes on */",
             "static const struct sys_letter sys_font_letters[] = {"]
    for code in CODES:
        cell, x0, y0, advance = letters[code]
        x, y = places.get(code, (0, 0))
        high, wide = cell.shape if cell is not None else (0, 0)
        lines.append("{%d,%d,%d,%d,%d,%d,%d,%.3ff}," % (code, x, y, wide, high, x0, y0, advance))
    data = packed(sheet.tobytes())
    lines += ["};", "#define SYS_FONT_PACKED_BYTES %d" % len(data), "static const unsigned char sys_font_packed[] = {"]
    lines += [",".join(map(str, data[i:i + 32])) + "," for i in range(0, len(data), 32)]
    lines += ["};"]
    os.makedirs(os.path.dirname(os.path.abspath(sys.argv[1])), exist_ok=True)
    with open(sys.argv[1], "w") as out:
        out.write("\n".join(lines) + "\n")
    print("the system layer's font sheet %dx%d: %d bytes in the program, %d unpacked" %
          (sheet.shape[1], sheet.shape[0], len(data), sheet.size))


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main()
