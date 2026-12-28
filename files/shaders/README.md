# The game's shaders for the Xbox 360

The first Xbox had no shaders to compile: the game sets that chip's mixing stages. OpenCE's generators (`game/source/platform/graphics/nv2a_psh.c`, `nv2a_vsh.c`) write each such setting as a shader text (GLSL), and a PC compiles it when it comes up.
An Xbox 360 cannot, so the texts of all that the game asks for on its maps, in every game type, were collected beforehand and are compiled here, on your computer.

`shader_file.py` says what is done, step by step; `sh build.sh`, one folder up, does it when something here has changed, and `sh scripts/build_shaders.sh` there does it alone.

| | |
|---|---|
| `texts/` | the texts, by the fingerprint the console looks them up by, and `list.txt`: when each goes in, and in which variants |
| `by_hand/` | the programs that take most of the chip's time, written by hand |
| `pairs/` | programs written for each other: smoke with a depth of its own |
| `own/` | the small programs of the console's layer: the loading screen's, the numbers over the picture, a picture stretched over the screen, the picture's edges smoothed (`own/smooth/`: EDGE SMOOTHING in VIDEO SETUP), and the HUD's meters drawn without a texture (`own/hudcode/`, off unless a setting asks for it: their programs are not in the file). All but those and the plain ones are carried in the game itself, compiled: `loading_shaders.h`, `blit_shaders.h` and `smooth_shaders.h` in `xbox360/graphics/`, `overlay_ping_shaders.h` in `xbox360/overlay/`, and `sys_shaders.h` in `xbox360/overlay/made/` |

Every program that is written anew, by a tool or by hand, is first run beside the compiler's on the same pixels, in the simulator that comes with xsdk, and goes in only when it gives the same colours.

## How the programs in `by_hand/` are written

Each instruction of the chip's arithmetic unit has a vector half, with up to three sources, and a scalar half, whose sources stand in the third one's place: so a vector half with two sources leaves it free. One instruction a line, the scalar half after `|`.

- `T0` to `T3` are the texture coordinates that the corner program hands on, `D0` and `D1` its colours; `c0` to `c20` the game's constants (`c0`+n: the first mixing constant of stage n, `c8`+n the second, `c16` and `c17` the last mixer's, `c20` the alpha test's);
  other lower-case names are registers, which the tool gives out.
- `.of <text> <variant>`: which program it stands for. `.literal <name> x y z w`: a constant of its own. `.given c8 x y z w`: a constant that the game always sets to this for the program. `.grey c0 c8`: constants whose red, green and blue it always sets the same.
- `.adds`: its colour is added to the picture, and alone is written. `.fades`: the picture is multiplied by one less its colour. `.covers`: it is laid over the picture by its alpha.
- `.unit <slots>`: textures whose colour is a direction of length one (2 x colour - 1). `.direction <slots>`: a cube map that holds each direction of length one. `.falls <slot> k0 k1 k2 k3`: a volume that holds how a light falls off, as a polynomial of the squared distance.

## `pairs/`

The chip pays at every pixel for each value that the corner program hands to the pixel program, and the first Xbox had fixed places for them. A folder is one corner program (`vertex.txt`: its text, the set of values it hands on, and the lines that give them) and the pixel programs that take them.
Those with `.tested` in their name compare the depth with the level's themselves and throw hidden points away, instead of giving the chip a depth for each.
