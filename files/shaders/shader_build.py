#!/usr/bin/env python3
"""Compiles recorded shaders for the Xbox 360's GPU (recorded by the game itself).

Run inside the halo360-shaders image from the repo root:
    docker run --rm -v "$PWD":/w -w /w halo360-shaders \
        python3 shaders/shader_build.py <a folder of them> [more folders] \
        --own shaders/own/plain.frag:00000001 --output build/shaders

Each recorded file (v_<hash>.glsl, f_<hash>.glsl) is OpenGL GLSL as OpenCE's
generators wrote it (nv2a_vsh.c, nv2a_psh.c). xost (xsdk's xenos-toolchain)
takes Vulkan GLSL through glslang, and the 360's GPU has no integer
instructions, so only the DECLARATIONS are rewritten here; the body stays the
generator's:
  - the loose uniforms become one std140 block, so each lands in a known
    constant register (xost: a block's bytes in consecutive registers, a
    member at byte offset o in register o/16, component (o%16)/4);
  - the values handed from vertex to pixel shader get fixed locations
    (VARYINGS below), the same in both stages;
  - samplers get binding = their texture stage;
  - packed vertex inputs (three numbers in one 32-bit word, unpacked with
    integer shifts) become plain vec4 inputs: the console unpacks them on the
    processor (decision D13);
  - a constant picked by a computed number (skinned models) is written the
    way xost turns into the GPU's address register.
The fingerprint in the file's name is of the ORIGINAL text, which the console
generates too and looks the compiled shader up by.

Output: <output>/halo_shaders.bin (see write_pack) and a report. With
--keep the rewritten sources and SPIR-V stay in <output>/work.
"""
import argparse
import multiprocessing
import re
import struct
import subprocess
import sys
from pathlib import Path

VARYINGS = {"xD0": 0, "xD1": 1, "xB0": 2, "xB1": 3, "xT0": 4, "xT1": 5, "xT2": 6, "xT3": 7, "xFog": 8}
SIZES = {"float": (4, 4), "vec2": (8, 8), "vec3": (12, 16), "vec4": (16, 16)}


def std140(members):
    """[(type, name, count or None)] -> [(name, byte offset, bytes)], total bytes."""
    offset, out = 0, []
    for kind, name, count in members:
        size, align = SIZES[kind]
        if count:
            size, align = 16 * count, 16  # (an array's elements are rounded up to 16 bytes)
        offset = (offset + align - 1) // align * align
        out.append((name, offset, size))
        offset += size
    return out, (offset + 15) // 16 * 16


VARIANT_MIX = 0x9E3779B1


def variant_fingerprint(fingerprint, mask):
    """The fingerprint a shortened pixel shader is kept under (the console works out the same:
    xbox360/graphics/xenon_d3d.inl)."""
    return fingerprint ^ ((mask * VARIANT_MIX) & 0xFFFFFFFF) if mask else fingerprint


# Trimmed pairs (2026-12-01). The GPU pays, at every pixel, for each value the vertex shader hands
# to the pixel shader, read or not: the console's bench drew a whole-screen layer with one texture
# sample in 2.33 ms with the generator's nine handed on and in 0.51 ms with two. So beside every
# pixel shader the file holds one that declares only the values it reads (its fingerprint mixed
# with TRIM_MIX), and for every vertex shader one for each such set that writes only those (its
# fingerprint mixed with the set). An entry of a pair carries 0x8000 and the set, a bit for each
# name in VARYINGS' order, in its seventh word. The console (xbox360/graphics/xgpu.c, draw_shaders)
# uses a pair only when it finds both.
TRIM_MIX = 0x7F4A7C15
VERTEX_TRIM_MIX = 0x85EBCA6B


def live_inputs(spirv):
    """The set of handed-on values a compiled pixel shader really reads: what is left of its
    inputs after spirv-opt has taken out everything that leads nowhere."""
    slim = spirv.with_suffix(".opt.spv")
    subprocess.run(["spirv-opt", "-O", str(spirv), "-o", str(slim)], check=True, stdout=subprocess.DEVNULL)
    text = subprocess.run(["spirv-dis", str(slim)], check=True, capture_output=True, text=True).stdout
    slim.unlink()
    mask = 0
    for name, bit in VARYINGS.items():
        if re.search(r"(OpLoad|AccessChain) \S+ %%%s\b" % name, text):
            mask |= 1 << bit
    return mask


def dense(mask, bit):
    return bin(mask & ((1 << bit) - 1)).count("1")


def trim_pixel(text, mask):
    """A rewritten pixel shader that declares only the handed-on values of mask, numbered from 0
    in VARYINGS' order; the others become constants (nothing that reaches the colour reads them)."""
    out = []
    for line in text.split("\n"):
        m = re.match(r"layout\(location = \d+\) in (\w+) (x\w+);$", line)
        if m and m.group(2) in VARYINGS:
            bit = VARYINGS[m.group(2)]
            if mask >> bit & 1:
                line = "layout(location = %d) in %s %s;" % (dense(mask, bit), m.group(1), m.group(2))
            else:
                line = "const %s %s = %s(0.0);" % (m.group(1), m.group(2), m.group(1))
        out.append(line)
    return "\n".join(out)


def trim_vertex(text, mask):
    """A rewritten vertex shader that writes only the handed-on values of mask, numbered as
    trim_pixel numbers them."""
    out, dropped = [], set()
    for line in text.split("\n"):
        m = re.match(r"layout\(location = \d+\) out (\w+) (x\w+);$", line)
        if m and m.group(2) in VARYINGS:
            bit = VARYINGS[m.group(2)]
            if mask >> bit & 1:
                line = "layout(location = %d) out %s %s;" % (dense(mask, bit), m.group(1), m.group(2))
            else:
                dropped.add(m.group(2))
                continue
        m = re.match(r"\s*(x\w+)(\.\w+)? = .*;$", line)
        if m and m.group(1) in dropped:
            continue
        out.append(line)
    return "\n".join(out)


def shorten(text, mask):
    """A pixel shader's source with the texture-coordinate work a draw does not need left out.

    The generator divides each stage's coordinates by their fourth number and multiplies them by a
    per-texture scale, for every stage, always: four or five of the GPU's instruction slots a stage,
    about 20 of the walls' 51. Most draws need neither: the vertex program leaves the fourth number
    at 1 (it never writes it), and the scale is 1 unless the texture is one addressed in texels.
    mask says which, a bit a stage: bits 0 to 3, stage n's fourth number is 1; bits 4 to 7, stage n's
    scale is 1. The console picks the variant for each draw from what it knows then.

    Bit 8 (2026-12-01): the range clamps that can never do anything are dropped as well
    (shaders/shader_ranges.py: what it takes as given is true of every draw, so the console
    sets this bit whenever it shortens at all)."""
    for stage in range(4):
        if mask & (1 << stage):
            text = text.replace("(vec4(xT%d.xyz / (xT%d.w != 0.0 ? xT%d.w : 1.0), 1.0))" % (stage, stage, stage),
                                "(vec4(xT%d.xyz, 1.0))" % stage)
        if mask & (16 << stage):
            text = text.replace(".xy * texture_scale[%d].xy)" % stage, ".xy)")
        if mask & (1 << stage):
            # (what is left is the coordinates themselves: said plainly, in case the compiler
            # makes a copy of them for the constructor)
            text = text.replace("(vec4(xT%d.xyz, 1.0)).xy" % stage, "xT%d.xy" % stage)
    if mask & 0x100:
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        import shader_ranges
        text = shader_ranges.tighten(text)[0]
    return text


# The HUD drawn with code (2026-12-05, HALO_XENON_HUD_CODE=1). A pixel shader
# variant whose mask carries a code number in bits 9 to 15 reads no texture at stage 0: its sample there is
# hudcode(the same coordinates), a function written for that HUD sheet's cell
# (console/xgpu/hudcode/hudcode_<code>.glsl), which works the texel out from the sheet's vector art. The
# meters' exact threshold read (POINT_THRESHOLD) goes too: the function gives exact thresholds itself.
HUD_CODE_FOLDER = Path(__file__).resolve().parent / "own/hudcode"
HUD_CODE_SAMPLE = re.compile(r"^\tt0 = texture\(tex0, (.*)\);$", re.M)
HUD_CODE_THRESHOLD = re.compile(r"\t\{\n\t\tvec2 uv = [^\n]*\n\t\tivec2 size = textureSize\(tex0, 0\);\n[^\n]*\n"
                                r"[^\n]*texelFetch[^\n]*\n[^\n]*\n\t\}\n")


# (2026-12-05) A pixel shader of 636 instruction slots hung the console's GPU and one of 443 ran; where between them the limit is was not found. Every HUD code variant, plain or
# trimmed, from the pack or the shader server, is refused above HUD_CODE_SLOTS (the largest made is 441).
HUD_CODE_SLOTS = 443


def instruction_slots(blob):
    """A container's code length in 12-byte slots (shaderOffset at 0x18; the record's sh_size 4 bytes in)."""
    blob = bytes(blob)
    record = struct.unpack(">I", blob[24:28])[0]
    return struct.unpack(">I", blob[record + 4:record + 8])[0] // 12


def hud_code_checked(blob, mask, name):
    """blob, unless a HUD code variant (mask >> 9) is longer than HUD_CODE_SLOTS: then ValueError."""
    if (mask >> 9) & 0x7F and instruction_slots(blob) > HUD_CODE_SLOTS:
        raise ValueError("%s: HUD code %d variant has %d instruction slots, over %d (the GPU hung on 636)" % (
            name, (mask >> 9) & 0x7F, instruction_slots(blob), HUD_CODE_SLOTS))
    return blob


def hud_code(text, mask):
    """The generator's pixel shader text with its stage-0 texture read made the HUD cell's code (mask >> 9)."""
    code = (mask >> 9) & 0x7F
    if not code:
        return text
    function = (HUD_CODE_FOLDER / ("hudcode_%03d.glsl" % code)).read_text()
    text, found = HUD_CODE_SAMPLE.subn(lambda m: "\tt0 = hudcode((%s).xy);" % m.group(1), text, count=1)
    if not found:
        raise ValueError("no stage-0 texture read to put HUD code %d in" % code)
    text = HUD_CODE_THRESHOLD.sub("", text)
    if "texelFetch" in text:
        raise ValueError("an exact threshold read left beside HUD code %d" % code)
    return text.replace("void main()\n", function + "void main()\n", 1)


def lowered(lower_ex, Module, spirv):
    """xost's answer for a SPIR-V file: (blob, manifest). (2026-12-04) When xost finds the shader
    needs more than the 16 registers a pixel shader may use, it is tried once more after spirv-opt -O,
    which folds what xost's own optimizer leaves live: f_9eb306c3 (every texture stage off, all its
    combiner inputs zero) needed 24 registers as glslang wrote it and fits after spirv-opt."""
    try:
        return lower_ex(Module.parse(spirv.read_bytes()), optimize=True)
    except Exception as e:  # (xost raises several kinds; only the register budget is retried)
        if type(e).__name__ != "RegisterBudgetError":
            raise
        folded = spirv.with_suffix(".folded.spv")
        subprocess.run(["spirv-opt", "-O", str(spirv), "-o", str(folded)], check=True, stdout=subprocess.DEVNULL)
        try:
            return lower_ex(Module.parse(folded.read_bytes()), optimize=True)
        finally:
            folded.unlink()


# The high-res HUD meters' exact segment thresholds (nv2a_psh.c, point_threshold, 2026-12-04): the
# generator reads one texel by its whole-number position (textureSize, texelFetch), which xost has
# no instructions for (no integers on this GPU). The same texel is read here with floats: the
# texture's size comes in texture_scale[0].zw (the console puts the width and height there for such
# a texture: xbox360/graphics/xenon_d3d.inl), and a sample at the texel's centre, from the
# largest level, is that texel exactly.
POINT_THRESHOLD = [
    ("\t\tivec2 size = textureSize(tex0, 0);", "\t\tvec2 size = texture_scale[0].zw;"),
    ("\t\tivec2 pixel = clamp(ivec2(floor(uv * vec2(size))), ivec2(0), size - 1);",
     "\t\tvec2 pixel = clamp(floor(uv * size), vec2(0.0), size - 1.0);"),
    ("\t\tfloat threshold = texelFetch(tex0, pixel, 0).r;",
     "\t\tfloat threshold = textureLod(tex0, (pixel + 0.5) / size, 0.0).r;"),
]


def rewrite(text, stage):
    """The recorded source -> (Vulkan GLSL for xost, uniform layout)."""
    lines = text.split("\n")
    if lines and lines[0].startswith("//"):
        lines = lines[1:]
    out, members, body = [], [], []
    skipping = False
    for line in lines:
        if skipping:  # (inside unpack_normpacked3: integer shifts, not needed)
            skipping = line != "}"
            continue
        if line.startswith("#version"):
            out.append("#version 450")
            continue
        m = re.match(r"uniform (sampler\w+) (\w+);$", line)
        if m:
            unit = int(re.search(r"(\d+)$", m.group(2)).group(1))
            body.append("layout(binding = %d) uniform %s %s;" % (unit, m.group(1), m.group(2)))
            continue
        m = re.match(r"uniform (float|vec2|vec3|vec4) (\w+)(?:\[(\d+)\])?;$", line)
        if m:
            members.append((m.group(1), m.group(2), int(m.group(3)) if m.group(3) else None))
            continue
        if line.startswith("uniform "):
            raise ValueError("a uniform this tool does not know: " + line)
        m = re.match(r"(out|in) (\w+) (x\w+);$", line)
        if m and m.group(3) in VARYINGS:
            body.append("layout(location = %d) %s %s %s;" % (VARYINGS[m.group(3)], m.group(1), m.group(2), m.group(3)))
            continue
        if line == "invariant gl_Position;":
            continue
        for given, written in POINT_THRESHOLD:
            if line == given:
                line = written
        if line.startswith("vec4 unpack_normpacked3(uint p)"):
            skipping = True
            continue
        m = re.match(r"layout\(location = (\d+)\) in uint v(\d+)_packed;$", line)
        if m:
            body.append("layout(location = %s) in vec4 v%s_in;" % (m.group(1), m.group(2)))
            continue
        line = re.sub(r"unpack_normpacked3\(v(\d+)_packed\)", r"v\1_in", line)
        # the vertex program's address register: a constant picked by a computed
        # number. The GPU's own address register takes floor() of a float, and
        # xost reads the form c[int(f) + k] as that (xsc.md, "run-time index")
        if line == "\tint a0 = 0;":
            line = "\tfloat a0 = 0.0;"
        line = re.sub(r"\ba0 = int\(floor\((.*)\)\);$", r"a0 = \1;", line)
        line = re.sub(r"c\[clamp\(a0 \+ (\d+), 0, 191\)\]", r"c[int(a0) + \1]", line)
        line = re.sub(r"c\[clamp\(a0, 0, 191\)\]", r"c[int(a0)]", line)
        # the fixed-function vertex shader writes one component of the position
        if line == "\tgl_Position = v0_in;":
            line = "\tgl_Position = vec4(v0_in.xy, v0_in.w - v0_in.z, v0_in.w);"
        if line == "\tgl_Position.z = gl_Position.w - gl_Position.z;":
            continue
        body.append(line)
    layout, size = std140(members)
    if members:
        out.append("layout(set = 0, binding = 0, std140) uniform %s_constants" % ("vs" if stage == "vert" else "ps"))
        out.append("{")
        for kind, name, count in members:
            out.append("\t%s %s%s;" % (kind, name, "[%d]" % count if count else ""))
        out.append("};")
    return "\n".join(out + body), layout, size


def write_pack(path, entries, share=False):
    """halo_shaders.bin, all numbers big-endian (the console's order):
      'HXSH', version 1, count
      count entries of 32 bytes: fingerprint, stage (0 vertex, 1 pixel),
        blob offset, blob bytes, literal offset, literal count,
        0 or 0x8000 + the handed-on set of a trimmed pair's shader (TRIM_MIX), 0
      then the blobs (each at a multiple of 32) and the literals
      (register index, four floats: 20 bytes each).
    share: entries with the same code and literals point at one copy of them (many shortened and trimmed
    variants compile to the same); the console reads such a file like any other (xbox360/graphics/xgpu.c
    read_pack takes each entry's offsets, and load copies the code out)."""
    header = 12 + 32 * len(entries)
    data, table, kept = bytearray(), [], {}
    for e in entries:
        same = (bytes(e["blob"]), tuple((r, tuple(v)) for r, v in e["literals"]))
        if share and same in kept:
            table.append(struct.pack(">8I", e["hash"], e["stage"], *kept[same], e.get("handed", 0), 0))
            continue
        while (header + len(data)) % 32:
            data.append(0)
        blob_at = header + len(data)
        data += e["blob"]
        while len(data) % 4:
            data.append(0)
        literal_at = header + len(data)
        for register, values in e["literals"]:
            data += struct.pack(">I4f", register, *values)
        kept[same] = (blob_at, len(e["blob"]), literal_at, len(e["literals"]))
        table.append(struct.pack(">8I", e["hash"], e["stage"], blob_at, len(e["blob"]), literal_at, len(e["literals"]),
                                 e.get("handed", 0), 0))
    path.write_bytes(b"HXSH" + struct.pack(">2I", 1, len(entries)) + b"".join(table) + bytes(data))


TOOLS = {}                 # what every compile needs: work, glslang, lower, Module (set before the pool's processes are made)


def spirv_of(text, source, stage):
    """glslang's answer for a rewritten text: (SPIR-V file, None) or (None, its first error)"""
    source.write_text(text)
    spirv = source.with_suffix(".spv")
    r = subprocess.run([TOOLS["glslang"], "-V", "-S", stage, "-o", str(spirv), str(source)], capture_output=True, text=True)
    if r.returncode:
        errors = [l for l in r.stdout.splitlines() if "ERROR" in l]
        return None, "glslang: " + (errors[0] if errors else r.stdout.strip()[:200])
    return spirv, None


def program_of(spirv):
    """xost's answer: (code, literals); what it wants beyond literals the console does not do"""
    blob, manifest = lowered(TOOLS["lower"], TOOLS["Module"], spirv)
    others = [e for e in manifest if not isinstance(e[0], int)]
    if others:
        raise ValueError("xost wants host setup this tool does not do: %r" % (others[:2],))
    return bytes(blob), [(reg, tuple(float(v) for v in vals)) for reg, vals in manifest]


def made(job):
    """One recorded text as it was generated (mask 0; looked at only, if it is wanted as variants alone) or in one variant: {text, spirv, layout, size, blob, literals} or {why}"""
    path, stage, mask, looked_at = job
    try:
        given = path.read_text()
        text, layout, size = rewrite(hud_code(shorten(given, mask), mask) if mask else given, stage)
    except ValueError as e:
        return {"why": "rewrite: %s" % e}
    spirv, why = spirv_of(text, TOOLS["work"] / (path.stem + ("_%02x" % mask if mask else "") + "." + stage), stage)
    if why or looked_at:
        return {"why": why}
    try:
        blob, literals = program_of(spirv)
        hud_code_checked(blob, mask, path.name)
    except Exception as e:  # (xost raises several kinds)
        return {"why": "xost: %s: %s" % (type(e).__name__, str(e)[:200])}
    return {"text": text, "spirv": spirv, "layout": tuple(layout), "size": size, "blob": blob, "literals": literals, "why": None}


def trimmed_pixel(job):
    """The partner of a pixel program that reads only the handed-on values it needs: {handed, blob, literals}, {} if it reads all nine, or {why}"""
    fingerprint, text, spirv = job
    try:
        handed = live_inputs(spirv)
        if handed == 0x1FF:
            return {}
        slim, why = spirv_of(trim_pixel(text, handed), TOOLS["work"] / ("trim_%08x.frag" % fingerprint), "frag")
        if why:
            raise ValueError(why)
        blob, literals = program_of(slim)
        if "hudcode" in text and instruction_slots(blob) > HUD_CODE_SLOTS:
            raise ValueError("trimmed HUD code variant has %d instruction slots, over %d" % (instruction_slots(blob), HUD_CODE_SLOTS))
        return {"handed": handed, "blob": blob, "literals": literals}
    except Exception as e:  # (left untrimmed: the console then uses the whole pair)
        return {"why": str(e)[:120]}


def trimmed_vertex(job):
    """A vertex program that hands on only the values of a set: {blob, literals} or {why}"""
    fingerprint, text, handed = job
    try:
        slim, why = spirv_of(trim_vertex(text, handed), TOOLS["work"] / ("trim_%08x_%03x.vert" % (fingerprint, handed)), "vert")
        if why:
            raise ValueError(why)
        blob, literals = program_of(slim)
        return {"blob": blob, "literals": literals}
    except Exception as e:
        return {"why": str(e)[:120]}


def check_variants(args, lower_ex, Module):
    """Every pixel shader of the folders, plain and fully shortened, in xost's simulator on the same
    pixels (texture coordinates with a fourth number of 1, texture scales of 1): the colours must agree,
    and so must which pixels the alpha test discards (each pixel is tried with the alpha reference at
    its own alpha and one either side)."""
    import random
    sys.path.insert(0, str(args.xost.resolve()))
    from xdis import simulate
    from xdis.container import Container
    work = Path("build/shaders/variant_check")
    work.mkdir(parents=True, exist_ok=True)
    random.seed(7)
    agree = differ = skipped = 0
    saved = []
    for folder in args.folders:
        for f in sorted(folder.glob("f_*.glsl")):
            plain = f.read_text()
            short = shorten(plain, 0x1FF)
            if short == plain:
                skipped += 1
                continue
            blobs = []
            try:
                for label, text in (("plain", plain), ("short", short)):
                    source, spirv = work / (f.stem + "_" + label + ".frag"), work / (f.stem + "_" + label + ".spv")
                    source.write_text(rewrite(text, "frag")[0])
                    subprocess.run([args.glslang, "-V", "-S", "frag", "-o", str(spirv), str(source)], check=True,
                                   stdout=subprocess.DEVNULL)
                    blob, manifest = lowered(lower_ex, Module, spirv)
                    blobs.append((bytes(blob), {reg: list(vals) for reg, vals in manifest if isinstance(reg, int)}))
            except Exception:  # (one that does not compile is the build's to report)
                skipped += 1
                continue
            slots = [Container(b).sh_size // 12 if hasattr(Container(b), "sh_size") else len(b) for b, _ in blobs]
            same = True
            for round_number in range(40):
                # interpolators at the locations rewrite gives them: two colours, two back colours,
                # four texture coordinates (fourth number 1), fog. The last 16 rounds are corners:
                # every colour, constant and texel exactly 0 or 1, where a dropped clamp would show
                corner = round_number >= 24
                unit = (lambda: float(random.getrandbits(1))) if corner else random.random
                registers = {n: [unit() for _ in range(4)] for n in range(4)}
                for n in range(4, 8):
                    registers[n] = [random.uniform(-2, 2), random.uniform(-2, 2), random.uniform(-1, 1), 1.0]
                registers[8] = [random.random()] * 4
                constants = {n: [unit() for _ in range(4)] for n in range(29)}
                texel_seed = random.getrandbits(30)
                for n in range(29, 33):
                    constants[n] = [1.0, 1.0, 1.0, 1.0]

                def fetch(slot, coordinates):
                    # (a made-up texture: a colour that depends on the stage and the place)
                    x, y = round(coordinates[0], 4), round(coordinates[1], 4)
                    if corner:
                        return [float((texel_seed >> (slot * 4 + n)) & 1) for n in range(4)]
                    return [abs((x * (slot + 2) + y * 3) % 1.0), abs((y * (slot + 5) - x) % 1.0), abs((x * y + slot) % 1.0),
                            abs((x + y * (slot + 1)) % 1.0)]

                def both(reference):
                    """(colour or None, discarded) from the plain and the short shader, with this alpha reference"""
                    out = []
                    for blob, literals in blobs:
                        values = dict(constants)
                        values[20] = [float(reference)] * 4
                        values.update(literals)
                        result = simulate.run(blob, registers, values, texture_fetch=fetch)
                        out.append((result.exports.get(0), bool(result.killed)))
                    return out

                # The alpha reference: first one that discards nothing, to learn the pixel's own
                # alpha; then that alpha as a byte and the bytes either side of it, which is right
                # at the alpha test's edge; then any byte. A discarded pixel must be discarded by
                # both; a kept one must have the same colour in both.
                references = [0]
                for reference in references:
                    (plain_colour, plain_killed), (short_colour, short_killed) = both(reference)
                    if reference == 0 and len(references) == 1 and plain_colour is not None:
                        alpha_byte = int(min(max(plain_colour[3], 0.0), 1.0) * 255.0 + 0.5)
                        references += [min(max(alpha_byte + step, 0), 255) for step in (-1, 0, 1)] + [random.randint(0, 255)]
                    if plain_killed != short_killed or (not plain_killed and (
                            plain_colour is None or short_colour is None or
                            any(abs(a - b) > 1e-5 for a, b in zip(plain_colour, short_colour)))):
                        same = False
                        print("DIFFER %s at alpha reference %d: plain %s%s short %s%s" % (
                            f.name, reference, plain_colour, " discarded" if plain_killed else "",
                            short_colour, " discarded" if short_killed else ""))
                        break
                if not same:
                    break
            agree += same
            differ += not same
            saved.append((slots[0] - slots[1], slots[0], f.name))
    saved.sort(reverse=True)
    print("%d pixel shaders agree, %d differ, %d not checked (no coordinate work, or not compiled)" % (agree, differ, skipped))
    if saved:
        total_before = sum(s[1] for s in saved)
        print("instruction slots: %d before, %d after (%.0f%% fewer); most saved %d of %d (%s)" % (
            total_before, total_before - sum(s[0] for s in saved), 100.0 * sum(s[0] for s in saved) / max(total_before, 1),
            saved[0][0], saved[0][1], saved[0][2]))
    sys.exit(1 if differ else 0)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("folders", nargs="*", type=Path, help="folders with texts, or files that name texts, a line each, in the order they shall have in the file")
    ap.add_argument("--output", type=Path)
    ap.add_argument("--single", type=Path, metavar="SOURCE",
                    help="compile one recorded source (v_<hash>.glsl or f_<hash>.glsl) and write the answer "
                         "for the console to --single-out")
    ap.add_argument("--single-out", type=Path)
    ap.add_argument("--variant", type=lambda v: int(v, 0), default=0,
                    help="with --single: the shortened variant of a pixel shader (see shorten)")
    ap.add_argument("--check-variants", action="store_true",
                    help="compile every pixel shader of the folders plain and fully shortened, run both in xost's "
                         "simulator on the same inputs, and report whether they agree and the slots saved")
    ap.add_argument("--xost", default=Path("libraries/xsdk/xenos-toolchain"), type=Path)
    ap.add_argument("--glslang", default="glslangValidator")
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--own", action="append", default=[], metavar="FILE:FINGERPRINT",
                    help="a shader of our own (shaders/own/plain.frag:00000001)")
    ap.add_argument("--listed-only", action="append", default=[], type=Path, metavar="FOLDER",
                    help="a folder whose pixel shaders (those no other folder has) go in only as the variants its "
                         "variants.txt lists, not also as generated and as 0x100: the console asks for no other with "
                         "HALO_XENON_SHORT_SHADERS=1, and the file has a limit of entries (tools/shaders/shader_list_pack.sh)")
    ap.add_argument("--jobs", type=int, help="compiles at a time (as many as the machine has processors)")
    ap.add_argument("--share-code", action="store_true", help="entries with the same code share one copy of it (write_pack)")
    args = ap.parse_args()
    sys.path.insert(0, str(args.xost.resolve()))
    from xsc.lower import lower_ex
    from xsc.spirv import Module

    if args.single:
        # one shader, for the console's request over the network:
        # big-endian words status (0 right), blob bytes, literal count; the blob; the
        # literals (register, four floats); or status 1 and a message
        stage = "vert" if args.single.name.startswith("v_") else "frag"
        try:
            text, _, _ = rewrite(hud_code(shorten(args.single.read_text(), args.variant), args.variant), stage)
            source = args.single_out.with_suffix("." + stage)
            spirv = args.single_out.with_suffix(".spv")
            source.write_text(text)
            r = subprocess.run([args.glslang, "-V", "-S", stage, "-o", str(spirv), str(source)], capture_output=True, text=True)
            if r.returncode:
                raise ValueError("glslang: " + r.stdout.strip()[:300])
            blob, manifest = lowered(lower_ex, Module, spirv)
            hud_code_checked(blob, args.variant, args.single.name)
            if any(not isinstance(e[0], int) for e in manifest):
                raise ValueError("xost wants host setup this tool does not do")
            if stage == "frag":
                sys.path.insert(0, str(Path(__file__).resolve().parent))
                import shader_valid_only
                blob = shader_valid_only.fix(bytes(blob))[0]
            literals = b"".join(struct.pack(">I4f", reg, *[float(v) for v in vals]) for reg, vals in manifest)
            args.single_out.write_bytes(struct.pack(">3I", 0, len(blob), len(manifest)) + bytes(blob) + literals)
            source.unlink(); spirv.unlink()
        except Exception as e:  # (xost raises several kinds)
            message = ("%s: %s" % (type(e).__name__, e)).encode()[:400]
            args.single_out.write_bytes(struct.pack(">3I", 1, len(message), 0) + message)
            sys.exit(1)
        return
    if args.check_variants:
        return check_variants(args, lower_ex, Module)
    if not args.folders or not args.output:
        ap.error("folders and --output are needed (or --single with --single-out)")
    work = args.output / "work"
    work.mkdir(parents=True, exist_ok=True)
    TOOLS.update(work=work, glslang=args.glslang, lower=lower_ex, Module=Module)
    sources = {}
    for folder in args.folders:
        for f in [Path(line) for line in folder.read_text().split()] if folder.is_file() else sorted(folder.glob("[vf]_*.glsl")):
            sources.setdefault(f.name, f)
    listed_only = set()
    for folder in args.listed_only:
        for f in sorted(folder.glob("[vf]_*.glsl")):
            if f.name not in sources:
                sources[f.name] = f
                if f.name.startswith("f_"):
                    listed_only.add(f.name)
    entries, failures, layouts = [], [], {}
    vertex_texts, pixel_texts = {}, []   # (what the trimmed pairs are made from)
    # shaders of our own, already in the form xost takes, under fixed fingerprints
    for given in args.own:
        path, fingerprint = given.rsplit(":", 1)
        path = Path(path)
        stage = "vert" if path.suffix == ".vert" else "frag"
        spirv = work / (path.name + ".spv")
        subprocess.run([args.glslang, "-V", "-S", stage, "-o", str(spirv), str(path)], check=True, stdout=subprocess.DEVNULL)
        blob, manifest = lowered(lower_ex, Module, spirv)
        entries.append({"hash": int(fingerprint, 16), "stage": 0 if stage == "vert" else 1, "blob": bytes(blob),
                        "literals": [(reg, tuple(float(v) for v in vals)) for reg, vals in manifest if isinstance(reg, int)]})
    # the shortened variants the console has asked for, a list beside the texts
    wanted = set()
    for folder in args.folders + args.listed_only:
        listed = folder / "variants.txt"
        if not folder.is_file() and listed.exists():
            for line in listed.read_text().split("\n"):
                parts = line.split()
                if len(parts) == 2:
                    wanted.add((parts[0], int(parts[1], 0)))
    # and each of those, and every pixel shader as generated, without its needless range clamps (bit 8):
    # what the console asks for with HALO_XENON_SHORT_SHADERS=1 since 2026-12-01
    wanted |= {(name, mask | 0x100) for name, mask in wanted if not mask >> 9}
    wanted |= {(name, 0x100) for name in sources if name.startswith("f_") and name not in listed_only}
    stage_of = lambda name: "vert" if name.startswith("v_") else "frag"
    names = [(name, 0) for name in sources] + [(name, mask) for name, mask in sorted(wanted) if mask and name in sources]
    # (the file's order is the order of these lists, whatever order the processes get done in)
    with multiprocessing.Pool(args.jobs) as pool:
        for (name, mask), one in zip(names, pool.map(made, [(sources[name], stage_of(name), mask, not mask and name in listed_only) for name, mask in names], chunksize=1)):
            if one["why"]:
                failures.append((name, ("variant %02x: " % mask if mask else "") + one["why"]))
            elif "blob" in one:
                fingerprint = variant_fingerprint(int(name[2:10], 16), mask)
                entries.append({"hash": fingerprint, "stage": 0 if stage_of(name) == "vert" else 1, "blob": one["blob"], "literals": one["literals"]})
                if not mask:
                    layouts.setdefault((stage_of(name), one["layout"], one["size"]), []).append(name)
                if stage_of(name) == "vert":
                    vertex_texts[fingerprint] = one["text"]
                else:
                    pixel_texts.append((fingerprint, one["text"], one["spirv"], name + (" variant %02x" % mask if mask else "")))
        # the trimmed pairs
        sets, trimmed_pixels, trimmed_vertices, trim_failures = set(), 0, 0, []
        for (fingerprint, _, _, name), one in zip(pixel_texts, pool.map(trimmed_pixel, [t[:3] for t in pixel_texts], chunksize=1)):
            if "why" in one:
                trim_failures.append("%s: %s" % (name, one["why"]))
            elif one:
                entries.append({"hash": fingerprint ^ TRIM_MIX, "stage": 1, "blob": one["blob"], "handed": 0x8000 | one["handed"], "literals": one["literals"]})
                sets.add(one["handed"])
                trimmed_pixels += 1
        pairs = [(fingerprint, text, handed) for fingerprint, text in sorted(vertex_texts.items()) for handed in sorted(sets)]
        for (fingerprint, _, handed), one in zip(pairs, pool.map(trimmed_vertex, pairs, chunksize=1)):
            if "why" in one:
                trim_failures.append("vertex %08x set %03x: %s" % (fingerprint, handed, one["why"]))
            else:
                entries.append({"hash": fingerprint ^ (((handed + 1) * VERTEX_TRIM_MIX) & 0xFFFFFFFF), "stage": 0, "blob": one["blob"], "handed": 0x8000 | handed, "literals": one["literals"]})
                trimmed_vertices += 1
    # (2026-12-04) FetchValidOnly off on the pixel-shader fetches whose result feeds another fetch's
    # coordinates (shaders/shader_valid_only.py: the stale registers of a quad's outside pixels gave another
    # mip level along triangle edges)
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import shader_valid_only
    valid_changed = 0
    for e in entries:
        if e["stage"] == 1:
            e["blob"], changed = shader_valid_only.fix(bytes(e["blob"]))
            valid_changed += changed
    print("FetchValidOnly cleared on %d fetches whose result feeds another fetch" % valid_changed)
    write_pack(args.output / "halo_shaders.bin", entries, args.share_code)
    report = ["%d of %d shaders compiled (%d vertex, %d pixel); %d bytes in %s" % (
        len(entries), len(sources), sum(e["stage"] == 0 for e in entries), sum(e["stage"] == 1 for e in entries),
        (args.output / "halo_shaders.bin").stat().st_size, args.output / "halo_shaders.bin")]
    for (stage, layout, size), names in sorted(layouts.items(), key=lambda kv: kv[0][0]):
        report.append("%s constants, %d registers, in %d shaders: %s" % (
            stage, size // 16, len(names),
            ", ".join("%s@c%d%s" % (n, o // 16, "" if o % 16 == 0 and s >= 16 else "." + "xyzw"[o % 16 // 4]) for n, o, s in layout)))
    report.append("trimmed pairs: %d pixel shaders, %d vertex shaders for %d sets of handed-on values (%s); %d not trimmed" % (
        trimmed_pixels, trimmed_vertices, len(sets), ", ".join("%03x" % h for h in sorted(sets)), len(trim_failures)))
    report += ["  not trimmed: " + line for line in trim_failures[:40]]
    for name, why in failures:
        report.append("FAILED %s: %s" % (name, why))
    (args.output / "report.txt").write_text("\n".join(report) + "\n")
    print("\n".join(report))
    if not args.keep:
        for f in work.iterdir():
            f.unlink()
        work.rmdir()
    sys.exit(1 if failures else 0)


if __name__ == "__main__":
    main()
