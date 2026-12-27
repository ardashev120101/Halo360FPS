#!/usr/bin/env python3
"""scripts/game/game.py: how the game's sources are compiled. It writes build/game.ninja, by which ninja does it, and the order in which scripts/game/merge_game.sh puts the results together.

scripts/build_game.sh runs it in the container with clang. A new source needs no word here: every .c file under game/source is found by itself, and so is every xenon_*.c under xbox360. How one is compiled goes by where it lies:

  game/source             the game, its own C of 2001: gnu89, no warnings, 16-bit letters, Microsoft's rules for structures
  game/source/platform    what the game asked of the first Xbox's system: gnu11, by the same rules, since the game's structures go through it
  xbox360 (xenon_*.c)     our side of the console's layer: by the console's own rules, and not in the look at the whole program
  libraries               each as its makers want it

EXTRA_CFLAGS: more words for every compile, behind all others."""
import os
from pathlib import Path

BUILD, SYSROOT = Path("build"), "build/sysroot"

# ---------- words that many share

# The processor and its C library. long double is 8 bytes long, as for the console's GCC. The library (newlib, which comes with that GCC) has threads and clocks in its headers only for whoever asks; xenon_threads.c is what they are.
# A thread's own variables lie at a fixed distance from register r2. Three of the game's functions have names that the console's library has, too: they get others. SDL's headers come last: a few sources name its types.
CONSOLE = f"""
    --target=powerpc-unknown-elf -mlong-double-64 -fno-pic -ffreestanding -include xbox360/system/xenon_builtins.h -DHALO_XENON -DXENON -Xclang -target-feature -Xclang +fsqrt
    -Dconsole_open=halo_console_open -Dconsole_close=halo_console_close -Duprintf=halo_uprintf
    -D_POSIX_THREADS -D_UNIX98_THREAD_MUTEX_ATTRIBUTES -D_POSIX_TIMEOUTS -D_POSIX_TIMERS -D_POSIX_MONOTONIC_CLOCK -D_POSIX_CLOCK_SELECTION -ftls-model=local-exec -fno-use-init-array
    -nostdlibinc -isystem {SYSROOT}/usr/include -isystem {SYSROOT}/xenon/include -idirafter /usr/powerpc-linux-gnu/include -iquote ."""

# What the game was written for, Microsoft's compiler and its rules: letters of 16 bits, one variable named in several files, small structures given back in registers, char with a sign, and nothing made faster by a rule of C that it
# breaks. No two calculations in one instruction (-ffp-contract=off): every machine in a system link game has to come to the same numbers. HALO_XENON_VEC_GUARD: a few functions
# that the vector unit would work out otherwise are kept out of it (game/source/bitmaps/bitmap_utilities.c)
WIDE = "wcslen wcsnlen wcschr wcsrchr wcscmp wcsncmp wcscpy wcsncpy wcscat wcsncat wmemchr wmemcmp wmemcpy wmemmove wmemset".split()
MICROSOFT = f"""
    -fms-extensions -fshort-wchar -fcommon -fno-pic -fno-strict-aliasing -fwrapv -fno-delete-null-pointer-checks -fno-omit-frame-pointer -ffp-contract=off -O2 -g {" ".join("-fno-builtin-" + w for w in WIDE)}
    -msvr4-struct-return -fsigned-char {CONSOLE} -DHALO_ASSERTIONS_OFF -mcpu=970 -maltivec -DHALO_XENON_VEC_GUARD"""

# (Halo's own files name each other without a folder as often as with one)
HALO = """. main cseries sound bink|saved films|saved games|cache units text tag_files structures shell shaders scenario render rasterizer physics objects objects/widgets networking models memory memory/zlib math tool items
    interface input hs game effects editor dialogs devices cutscene camera bungie_net bitmaps ai"""
HALO = [n for part in HALO.split("|") for n in ([part] if part.startswith("saved ") else part.split())]
OWN = sorted({n.split("/")[0] for n in HALO} - {"."})   # (the folders with Halo's own code; what was added lies beside them)
KIT = "-idirafter game/include/xdk"   # (what stands for the first Xbox's development kit)

GAME = f"""{MICROSOFT} -std=gnu89 -D__STRICT_ANSI__ -w -Wno-error=incompatible-pointer-types -Wno-error=incompatible-function-pointer-types -Wno-error=int-conversion -Wno-error=implicit-function-declaration
    -Wno-error=implicit-int -Wno-error=return-type -include game/include/halo_linux_prefix.h -include build/generated/halo_msvc_semantics.h -Igame/include -iquote build/generated -DDEBUG -Dxbox
    {" ".join(f'-I"{Path("game/source") / n}"' for n in HALO)} {KIT}"""
PLATFORM = f"""{MICROSOFT} -std=gnu11 -D_GNU_SOURCE -DHALO_LINUX_PLATFORM_LAYER -Wall -Wno-unused-function -Wno-unknown-pragmas -Wno-microsoft-anon-tag -Wno-pragma-pack -Wno-ignored-attributes
    -Wno-duplicate-decl-specifier -Wno-missing-braces -Wno-unused-variable -Wno-ignored-pragmas -include game/include/halo_linux_prefix.h -include build/generated/platform_msvc_semantics.h -Igame/include
    -Ilibraries/tomlc17 -Ilibraries/expat -Ilibraries/kcp -Ilibraries/monocypher -Ilibraries/zlib -Igame/source -Igame/source/cseries {KIT}"""
LAYER = f"{CONSOLE} -iquote game/source -iquote game/include -O2 -g -Wall -Wextra -ffp-contract=off"
WHOLE = " -flto=full"   # (what goes into the look at the whole program)

# Stand-ins for what the game has on a PC and not here: each gives way to a real function of its name
WEAK = "xbox360/system/left_out.c"

# ---------- who is compiled how: the first line that fits

KINDS = [
    ("game/source/platform/files/posix_files.c", f"-std=gnu11 -D_GNU_SOURCE -D_FILE_OFFSET_BITS=64 -fno-pic -O2 -g -Wall {CONSOLE} -iquote game/source"),
    ("game/source/platform/", PLATFORM + WHOLE),
    ("game/source/main/main.c", GAME + r' -DHALO_BUILD_NUMBER=0 -DHALO_BUILD_FLAVOR=\"debug\" -DHALO_BUILD_REPOSITORY=\"\"' + WHOLE),
    ("game/source/shell/shell_xbox.c", GAME + " -Dmain=halo_main"),                     # (the console's own start calls it, by this name)
    ("game/source/", GAME + WHOLE),
    ("build/generated/", PLATFORM + " -iquote game/source/platform/graphics -iquote game/source/platform/files" + WHOLE),
    (WEAK, f"--target=powerpc-unknown-elf -mlong-double-64 -fno-pic -ffreestanding -O2 -w -nostdlibinc -isystem {SYSROOT}/xenon/include"),
    ("xbox360/start/xenon_loading_light.c", LAYER + " -maltivec"),
    ("xbox360/", LAYER),
    ("libraries/stb_vorbis/", GAME + WHOLE),
    ("libraries/musl-math/", f"{MICROSOFT} -std=gnu11 -w -Ilibraries/musl-math/include -include libraries/musl-math/include/libm.h" + WHOLE),
    ("libraries/zlib/", f"{MICROSOFT} -std=gnu11 -DZ_PREFIX -Dz_errmsg=z_port_errmsg -w" + WHOLE),
    ("libraries/expat/", f"{MICROSOFT} -std=gnu11 -Ilibraries/expat -w" + WHOLE),
    ("libraries/", f"{MICROSOFT} -std=gnu11 -w" + WHOLE),
]
# (read by another source, not compiled for themselves)
PARTS = {"libraries/expat/xcsinc.c", "libraries/expat/xmltok_impl.c", "libraries/expat/xmltok_ns.c", "xbox360/start/xenon_loading_start.c"}
LIBRARIES = ["tomlc17", "expat", "kcp", "monocypher", "zlib", "musl-math/src", "stb_vorbis"]
# made here: (file, how, what it is made of)
MADE = [
    ("build/generated/halo_msvc_semantics.h", "python3 scripts/game/semantics.py --output $out --all-inlines " + " ".join(f'--tags "game/source/{n}" --inlines "game/source/{n}"' for n in OWN) + " --inlines game/include/xdk", ["scripts/game/semantics.py"]),
    ("build/generated/platform_msvc_semantics.h", "python3 scripts/game/semantics.py --output $out --inlines game/include/xdk", ["scripts/game/semantics.py"]),
    ("build/generated/hud_hires_assets.c", "python3 scripts/game/embed_assets.py $out", ["scripts/game/embed_assets.py", *sorted(p.as_posix() for p in Path("game/assets").rglob("*") if p.is_file())]),
    ("build/generated/server_ui_assets.c", "python3 scripts/game/server_ui_embed.py $out", ["scripts/game/server_ui_embed.py", "scripts/game/server_sim.py", *sorted(p.as_posix() for p in Path("game/assets/server_ui").glob("*"))]),
]
# These go into the program behind the game, in this order: its `main`, the stand-ins, and our side of what calls the Xbox's own system
BEHIND = ["game/source/shell/shell_xbox.c", WEAK, *(f"xbox360/{n}.c" for n in (
    "drives/xenon_floor", "start/xenon_loading", "start/xenon_main", "network/xenon_net", "system/xenon_not_here", "controllers/xenon_pads", "sound/xenon_sound"))]


def sources():
    found = [*Path("game/source").rglob("*.c"), *Path("xbox360").rglob("xenon_*.c"), Path(WEAK), *(p for n in LIBRARIES for p in (Path("libraries") / n).glob("*.c"))]
    return sorted(p.as_posix() for p in found if p.as_posix() not in PARTS) + [out for out, _, _ in MADE if out.endswith(".c")]


def words(source):
    return " ".join(next(flags for where, flags in KINDS if source.startswith(where)).split())


def object_of(source):
    return "build/obj/" + source[:-2] + ".o"


def in_order(names):
    """as scripts/game/link_order.txt has them; what it does not name goes to the end"""
    known = [n for n in Path("scripts/game/link_order.txt").read_text().splitlines() if n and not n.startswith("#")]
    place = {n: i for i, n in enumerate(known)}
    return sorted(names, key=lambda n: (place.get(n, len(place)), n))


def main():
    def escaped(path):
        return path.replace("$", "$$").replace(" ", "$ ").replace(":", "$:")
    extra = " ".join(os.environ.get("EXTRA_CFLAGS", "").split())
    lines = ["# made by scripts/game/game.py: do not edit", "ninja_required_version = 1.8", "builddir = build", "",
             "rule cc", "  command = clang -MMD -MF $out.d $words -c $in -o $out", "  depfile = $out.d", "  deps = gcc", "  description = $in", "", "rule weak", "  command = clang $words -c $in -o $out && powerpc-linux-gnu-objcopy --weaken $out", "  description = $in", "",
             "rule make", "  command = $how", "  description = $out", ""]
    for out, how, inputs in MADE:
        lines += [f"build {out}: make | {' '.join(map(escaped, inputs))}", f"  how = {how.replace('$out', out)}", ""]
    names, headers = sources(), " ".join(out for out, _, _ in MADE if out.endswith(".h"))
    for name in names:
        lines += [f"build {escaped(object_of(name))}: {'weak' if name == WEAK else 'cc'} {escaped(name)} || {headers}", f"  words = {(words(name) + ' ' + extra).strip().replace('$', '$$')}", ""]
    lines += ["default " + " ".join(escaped(object_of(n)) for n in names), ""]
    BUILD.mkdir(exist_ok=True)
    (BUILD / "game.ninja").write_text("\n".join(lines))
    together = in_order(n for n in names if n not in BEHIND)
    (BUILD / "game.txt").write_text("".join(f'"{object_of(n)}"\n' for n in together))
    (BUILD / "behind.txt").write_text("".join(object_of(n) + "\n" for n in BEHIND))
    print(f"{len(names)} sources")


if __name__ == "__main__":
    main()
