#!/usr/bin/env python3
"""make.py <a release's folder> <the address of its sources> <new file>: the installer of Halo 360 FPS, one HTML file that a player downloads and opens with a double-click on a Mac, on Windows or on Linux.

<a release's folder> is an unpacked download, "Halo 360 FPS <version>": the program for Aurora, its shaders and its pictures there come out of "on the USB drive/halo", the licences out of "licenses". The address is where that version's
sources are, which its licence (AGPL) asks for; the page links to it.
Into the file go this folder's page, style, scripts and pictures, the letters, the program, packed, and the licences. It holds nothing of the game's own. A page opened from the disk may load nothing, and this one may not
send anything either: its first lines tell the browser so (Content-Security-Policy), and name the one script and the one style that may run by their sums."""
import base64
import gzip
import hashlib
import html
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
FONTS = HERE.parent / "game/assets/fonts"
# (in the order in which they are written to a drive: Aurora lists the folder as soon as it has the program, and takes the pictures out of nxeart only then)
PROGRAM = ["halo_shaders.bin", "nxeart", "default.xex"]
# what stands in each of them, at its beginning and further on
MARKS = {"default.xex": (b"XEX2", b"Halo 360 FPS"), "nxeart": (b"LIVE", b"nxecover.jpg")}
KINDS = {".svg": "image/svg+xml", ".webp": "image/webp", ".ttf": "font/ttf"}


def main(release, source, out):
    named = re.fullmatch(r"Halo 360 FPS (\d[\w.]*)", release.name)
    if not named:
        sys.exit(f"{release} is not the folder of a release: Halo 360 FPS <version>")
    if not source.startswith("https://"):
        sys.exit(f"not an address of sources: {source}")
    if out.exists():
        sys.exit(f"{out} is there already: a new file, please")
    page = (HERE / "index.html").read_text(encoding="utf-8")
    style = with_files((HERE / "style.css").read_text(encoding="utf-8"), r'url\("([\w./-]+)"\)', 'url("{}")')
    script = (HERE / "page.js").read_text(encoding="utf-8")
    page = page.replace('<link rel="stylesheet" href="style.css">', f"<style>{style}</style>")
    page = with_files(page, r'(?<=src=")([\w-]+\.webp)(?=")', "{}")
    page = with_files(page, r'(?<=href=")(icon\.svg)(?=")', "{}")
    for name, what in {
        "what may run": f"default-src 'none'; script-src {summed(script)}; style-src {summed(style)}; img-src data:; font-src data:; worker-src blob:; base-uri 'none'; form-action 'none'",
        "version": named[1],
        "source": html.escape(source),
        "licences": licences(release),
        "program": "\n".join(packed(release, name) for name in PROGRAM),
        "maker": as_text((HERE / "xiso-worker.js").read_text(encoding="utf-8") + "\n" + (HERE / "maker.js").read_text(encoding="utf-8")),
        "page": as_text(script),
    }.items():
        if page.count("{{" + name + "}}") != 1:
            sys.exit(f"index.html has not one place for {name}")
        page = page.replace("{{" + name + "}}", what)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(page, encoding="utf-8")
    print(f"the installer of Halo 360 FPS {named[1]}: {out}, {out.stat().st_size:,} bytes")


def with_files(text, names, instead):
    """the files of this folder (the letters are elsewhere) that a text names, in place of their names"""
    def data(found):
        file = FONTS / Path(found[1]).name if found[1].startswith("fonts/") else HERE / found[1]
        return instead.format(f"data:{KINDS[file.suffix]};base64,{base64.b64encode(file.read_bytes()).decode()}")
    return re.sub(names, data, text)


def summed(text):
    return f"'sha256-{base64.b64encode(hashlib.sha256(text.encode()).digest()).decode()}'"


def as_text(script):
    if re.search(r"</script|<!--", script, re.I):
        sys.exit("a script holds what would end it in a page: </script or <!--")
    return script


def packed(release, name):
    there = release / "on the USB drive/halo" / name
    data = there.read_bytes() if there.is_file() else b""
    begins, holds = MARKS.get(name, (b"", b""))
    if not data or not data.startswith(begins) or holds not in data:
        sys.exit(f"{there} is not there, or not the one of the public version")
    text = base64.b64encode(gzip.compress(data, 9, mtime=0)).decode()
    return f'<script type="text/plain" class="program" data-name="{name}" data-size="{len(data)}" data-sha256="{hashlib.sha256(data).hexdigest()}">{text}</script>'


def licences(release):
    texts = sorted(p for p in (release / "licenses").glob("*") if p.is_file())
    if not texts:
        sys.exit(f"{release} has no licences")
    return "\n".join(f"<h3>{html.escape(t.stem)}</h3>\n<pre>{html.escape(t.read_text(encoding='utf-8', errors='replace'))}</pre>" for t in texts)


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(Path(sys.argv[1]).resolve(), sys.argv[2], Path(sys.argv[3]))
