
# The sources of Halo 360 FPS

Everything that the game is built from. To play it you need none of this: the README one folder up says how.

## What is where

| Folder | What it is |
|---|---|
| `game/` | the game: `source/`, and in `assets/` the pictures, letters and menus that go into the program |
| `xbox360/` | the layer between the game and the console |
| `libraries/` | what others have written, a folder for each. `libxenon/` and `xsdk/` are submodules, held at one commit each. Our own library for the controllers is here, too |
| `shaders/` | the game's shaders, as texts and as programs written by hand, and what compiles them for this console's graphics chip |
| `installer/` | the installer: a page that `make.py` puts into one file together with the game's program |
| `scripts/` | what `build.sh` runs: a script for each part, and their helpers in folders |
| `licenses/` | the licences of all that is in the game's program; the installer shows them |

### `game/source/`

Halo's own code is in the folders its makers gave it: `ai`, `units`, `physics`, `render` and so on. Beside them stands what was added:

| Folder | What it does |
|---|---|
| `scheduler/` | the game's step and its pictures, cut into jobs for the console's six hardware threads |
| `drawing/` | what is drawn and in which order, what is left out because nobody can see it, and effects |
| `speed/` | searches that are answered from what was found before |
| `levels/` | levels and saved games from the drive: turned into this processor's order of bytes, checked, and loaded before they are needed |
| `menus/` | the menus and their pages, the HUD, letters and buttons |
| `gameplay/` | more kinds of game, and standing on a moving vehicle |
| `bots/` | computer players, and the pages on which they are chosen |
| `online/` | games over a network: co-op, chat, votes, the list of internet games |
| `other_maps/` | maps of Halo PC's Custom Edition and of the Master Chief Collection, and mods |
| `platform/` | what the game asked of the first Xbox's system: graphics, sound, controllers, network, files |
| `support/` | the version's name, settings and stand-ins |

### `xbox360/`

`layer.h` says what the game may ask of the console, `door.h` what we ask of the Xbox's own system, and `places.h` what lies where in the memory.

| Folder | What it does |
|---|---|
| `start/` | from A in Aurora to the main menu, with the loading screen |
| `graphics/` | the drawing, with the graphics chip's own commands |
| `overlay/` | the numbers over the picture: frames a second, and how busy the processor and the graphics chip are |
| `guide/` | the Xbox's own pages over the game |
| `controllers/` | asks the Xbox's own system what the controllers do, and hands it to our library in `libraries/xenon-controllers/`, which works out whose is whose |
| `sound/`, `network/`, `drives/` | what their names say |
| `crash/` | the page that says why Halo stopped |
| `system/` | threads, memory, the clock, and what the C library stands on |

### `scripts/`

`build.sh`, beside this page, runs the first three, one after the other. Each of them can be run alone, too; the third needs what the first two made.

| | What it does |
|---|---|
| `scripts/build_game.sh` | builds the game |
| `scripts/build_shaders.sh` | makes the file of its shaders |
| `scripts/build_installer.sh` | makes the installer, with both of them in it |
| `scripts/common.sh` | what the three share: the compilers, and which versions of the two submodules |
| `scripts/docker/` | the recipes of the compilers |
| `scripts/game/` | helpers that compile the game |
| `scripts/xbox360/` | helpers that make a program of the Xbox's own system out of it |

A comment may name a file that is not here, such as `docs/dedicated_server.md` or `port/windows/`. It is one of [OpenCE](https://github.com/OpenCommunityEdition/OpenCE)'s own, for the game on other machines.

## Build it

In this folder:

    sh build.sh

It needs Docker and git, and makes three things:

| File | What it is |
|---|---|
| `build/default.xex` | the game |
| `build/halo_shaders.bin` | its shaders, made again only when something in `shaders/` changed |
| `Halo-360-FPS-Installer.html`, at the top of the repository | the installer, with both of them in it |

The first time takes about an hour, for one of the compilers is made from its sources. After that it takes some minutes, and ten minutes to half an hour more when the shaders changed. `git clone --recurse-submodules` brings the two submodules along. If they are not there, as in a ZIP from GitHub, `build.sh` fetches them at the same commits.

To try a build, open the installer it made and choose your disc image and your USB drive. If the game is on that drive already, only what changed is written.

Each part has a script of its own in `scripts/`, for when you want only that one.

## Put out a new version

1. Raise the last number in `VERSION`.
2. If the version is your own, put your repository's address into `build.sh`: the installer links to it, as the licence asks. If you added someone else's code, put its licence into `licenses/`.
3. Run `sh build.sh`, and try the game on an Xbox.
4. Give out the new `Halo-360-FPS-Installer.html`.

To update, players open the new installer and choose the same disc image and USB drive as before. It writes only what changed and leaves their saved games alone. The game does not tell them about new versions.



## The first two days

| | | |
|---|---|---|
| <img src="files/README/01-first-picture-2026-11-30.jpg" alt="A room without textures, in plain colours"> | <img src="files/README/02-walls-first-pass-2026-11-30.jpg" alt="The same room with grey walls"> | <img src="files/README/03-cryo-bay-2026-11-30.jpg" alt="The room with its textures, very dark, a man in green"> |
| 30 November 2026: the first picture. | The walls, with one layer of their textures. | All of their layers. |
| <img src="files/README/04-cryo-bay-cube-maps-2026-11-30.jpg" alt="The room lit, the man still green"> | <img src="files/README/05-vehicle-level-intro-2026-11-30.jpg" alt="Waves on a beach, soldiers and a rifle in plain green"> | <img src="files/README/06-cryo-bay-lit-2026-11-30.jpg" alt="The room lit, the man in his own colours, words on the screen"> |
| The room is lit. | A second level. Soldiers and weapons are still green. | Colours as they should be, and words on the screen. |
| <img src="files/README/07-cryo-bay-mipmaps-short-shaders-2026-12-01.jpg" alt="The same room"> | <img src="files/README/08-vehicle-level-mipmaps-short-shaders-2026-12-01.jpg" alt="A dropship over the sea"> | <img src="files/README/09-blood-gulch-2026-12-01.jpg" alt="Blood Gulch, seen over a rifle"> |
| 1 December: a little faster. | The second level again. | Blood Gulch for the first time. |

The numbers in the corners are how many pictures a second the console made in the test runs of that time. By Christmas it was sixty.

