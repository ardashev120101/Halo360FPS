#!/usr/bin/env python3
"""The console's shader file with the pixel shaders written anew (shaders/shader_simplify.py, 2026-12-21).

    docker run --rm -v "$PWD":/w -w /w halo360-shaders python3 shaders/shader_simple_pack.py \
        <halo_shaders.bin> <out folder> [--of <hash>[:<variant>],...] [shader text folders...]

Takes a whole shader file and changes only the entries of the pixel shaders the
console asks for in their shortened variants (the shader list's variants.txt, bit 8): each text is written anew, compiled,
and its program run in the simulator against the program the file holds for that entry, as the console would use it: the
variant itself and its trimmed partner (the one that reads only the values handed on that it needs), each with the
literals of its own entry. An entry is changed only when its new program is shorter and gives the same colours and the
same discards (shaders/shader_simplify_check.py, same); every other entry, and every fingerprint, stays as it was.
The trimmed partner keeps the set of handed-on values it had, so the vertex shader it is paired with is still in the file.

Writes <out folder>/halo_shaders.bin and report.tsv (one line an entry looked at: fingerprint, variant, slots of the
file's program and of the new one, untrimmed and trimmed, the largest difference in 1/255, what was done). About a minute.
"""
import argparse
import glob
import multiprocessing
import struct
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, "libraries/xsdk/xenos-toolchain")
import shader_build  # noqa: E402
import shader_simplify  # noqa: E402
import shader_simplify_check as check  # noqa: E402
import shader_valid_only  # noqa: E402


def read_pack(path):
    """[{hash, stage, blob, literals, handed}] in the file's order"""
    data = Path(path).read_bytes()
    assert data[:4] == b"HXSH", path
    version, count = struct.unpack_from(">2I", data, 4)
    assert version == 1, path
    entries = []
    for i in range(count):
        fingerprint, stage, blob_at, blob_bytes, literal_at, literal_count, handed, _ = struct.unpack_from(">8I", data, 12 + 32 * i)
        literals = [struct.unpack_from(">I4f", data, literal_at + 20 * k) for k in range(literal_count)]
        entries.append({"hash": fingerprint, "stage": stage, "blob": data[blob_at:blob_at + blob_bytes],
                        "literals": [(r[0], tuple(r[1:])) for r in literals], "handed": handed})
    return entries


def program(entry):
    """(blob, {register: four numbers}) as the simulator takes it"""
    return bytes(entry["blob"]), {r: list(v) for r, v in entry["literals"]}


def compiled(text, work, name, rewritten=False):
    """{blob, literals} of a pixel shader's text, as shader_build puts an entry in the file"""
    blob, literals = check.compiled(text, work, name, rewritten=rewritten)
    return {"blob": shader_valid_only.fix(bytes(blob))[0], "literals": [(r, tuple(v)) for r, v in sorted(literals.items())]}


def one(job):
    """(fingerprint, variant, [new entries by hash], report line)"""
    name, mask, path, plain, trimmed = job
    fingerprint = int(name[2:10], 16)
    words = ["%08x" % fingerprint, "%x" % mask]
    with tempfile.TemporaryDirectory() as work:
        try:
            text = shader_build.shorten(Path(path).read_text(), mask)
            anew = shader_simplify.simplify(text)
        except shader_simplify.Unreadable as e:
            return [], "\t".join(words + ["-", "-", "-", "-", "0", "not read: %s" % str(e)[:60]])
        changed, line = [], []
        for label, entry, made in (("plain", plain, lambda: compiled(anew, work, "plain")),
                                   ("trimmed", trimmed, lambda: compiled(shader_build.trim_pixel(shader_build.rewrite(anew, "frag")[0],
                                                                                          trimmed["handed"] & 0x1FF),
                                                                 work, "trimmed", rewritten=True) if trimmed else None)):
            if entry is None:
                line += ["-", "-"]
                continue
            try:
                new = made()
            except Exception as e:
                return [], "\t".join(words + ["-", "-", "-", "-", "0", "not compiled anew (%s): %s" % (label, str(e)[:120])])
            old_slots, new_slots = check.slots(bytes(entry["blob"]))[0], check.slots(new["blob"])[0]
            line += [str(old_slots), str(new_slots)]
            if new_slots >= old_slots:
                continue
            try:
                worst = check.same(text, program(entry), program(new), fingerprint ^ mask,
                                   handed=entry["handed"] & 0x1FF if label == "trimmed" else None)
            except ValueError as e:
                return [], "\t".join(words + line + ["0", "DIFFERS (%s): %s" % (label, str(e)[:200])])
            changed.append(dict(entry, blob=new["blob"], literals=new["literals"], worst=worst))
        word = "changed %d" % len(changed) if changed else "kept: not shorter"
        return changed, "\t".join(words + (line + ["-"] * 4)[:4] + ["%.4f" % max([c["worst"] for c in changed] or [0.0]), word])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pack")
    ap.add_argument("out", type=Path)
    ap.add_argument("folders", nargs="*")
    ap.add_argument("--of")
    args = ap.parse_args()
    entries = read_pack(args.pack)
    by_hash = {(e["hash"], e["stage"]): e for e in entries}
    jobs = []
    for name, mask, path in check.listed(args.folders or sorted(glob.glob("out/shader_list/maps/*"))):
        if args.of and not any(name[2:10] == a.split(":")[0] and (":" not in a or mask == int(a.split(":")[1], 16))
                               for a in args.of.split(",")):
            continue
        variant = shader_build.variant_fingerprint(int(name[2:10], 16), mask)
        plain = by_hash.get((variant, 1))
        if plain is None:
            continue
        jobs.append((name, mask, path, plain, by_hash.get((variant ^ shader_build.TRIM_MIX, 1))))
    with multiprocessing.Pool() as pool:
        results = pool.map(one, jobs, chunksize=1)
    replaced = {}
    for changed, _ in results:
        for entry in changed:
            replaced[(entry["hash"], entry["stage"])] = entry
    out = [replaced.get((e["hash"], e["stage"]), e) for e in entries]
    args.out.mkdir(parents=True, exist_ok=True)
    shader_build.write_pack(args.out / "halo_shaders.bin", out, share=True)
    (args.out / "report.tsv").write_text("".join(line + "\n" for _, line in results))
    lines = [line.split("\t") for _, line in results]
    differ = [l for l in lines if l[-1].startswith(("DIFFERS", "not compiled"))]
    before = sum(int(l[2]) + (int(l[4]) if l[4] != "-" else 0) for l in lines if l[2] not in ("-",) and l[3] != "-")
    after = sum(min(int(l[2]), int(l[3])) + (min(int(l[4]), int(l[5])) if l[4] != "-" else 0) for l in lines if l[2] != "-" and l[3] != "-")
    print("%s: %d entries; %d variants looked at, %d entries changed; %d differ or did not compile (kept as they were)" % (
        args.out / "halo_shaders.bin", len(out), len(jobs), len(replaced), len(differ)))
    print("arithmetic slots of the entries looked at: %d before, %d after (%.0f%%)" % (before, after, 100.0 * after / max(before, 1)))
    for l in differ[:10]:
        print("  " + " ".join(l)[:240])


if __name__ == "__main__":
    main()
