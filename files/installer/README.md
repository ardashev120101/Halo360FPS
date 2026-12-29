# The installer of Halo 360 FPS

One file, `Halo-360-FPS-Installer.html`, for Mac, Windows and Linux. The player downloads it and opens it with a double-click, picks the disc image of their own Halo: Combat Evolved and a USB drive, and it makes the folder that Aurora starts:

    Halo 360 FPS/
      default.xex         our program, for the Xbox's own system
      halo_shaders.bin    its shaders
      nxeart              its pictures in Aurora: cover, background, banner and two screenshots
      maps/               the disc's 24 maps, byte for byte, and loading.tga

Nothing is compiled or converted. The only thing made is `loading.tga`, the loading screen's picture, which is inside the disc's `default.xbe`. It all happens in the browser. The file holds everything it needs, our program too (17 MB, packed), so it works without the internet. It can load nothing and send nothing: its first
lines tell the browser so (Content-Security-Policy).

It needs Chrome or Edge: only they let a page write to a drive. In another browser the page says so; the player then opens the file with one of these two.

## Files

| File | What it does |
|---|---|
| `index.html`, `style.css`, `page.js` | the page: a series of screens, one at a time |
| `maker.js` | the worker that makes the folder |
| `xiso-worker.js` | OpenCE's reader of disc images, which checks each map as the game does |
| `picture.webp` | the Master Chief in the snow of Assault on the Control Room, drawn by the game itself |
| `aurora-1.webp` to `aurora-4.webp` | what to press in Aurora: its menus drawn from the places, colours, font and icons of its own skin (0.7b.2), dark but for the buttons meant |
| `make.py` | puts all of it, a release's program and its licences into the one file |

`index.html` is not opened by itself: `make.py` fills in what stands in double braces there.

## Make it

`sh build.sh`, one folder up, makes it, with the game and the shaders that it has just built. In the end that runs this:

    python3 installer/make.py "<Halo 360 FPS version>" <address of its sources> Halo-360-FPS-Installer.html

The first is the folder of an unpacked release, or what `build.sh` lays out in the same way (`build/release`). The file then goes beside that release's download. It may as well lie on a web server (https) and be opened from there; nothing in it changes.

## The two questions at its beginning

- **Is the Xbox unlocked?** A No leads to BadBuilder, which has programs for Windows alone. With nothing chosen in it, it makes a BadUpdate drive, which is started from inside a game; that is why the page says to choose ABadAvatar. "Show me how" opens a film on YouTube that shows it (BTalksTech, "How To Mod Any Xbox 360 With Just a Usb In 5 Minutes!"). Whoever has an Xbox unlocked by hardware (RGH, JTAG) says yes; Halo was not tried on one.
- **Is there a dashboard?** BadBuilder puts Aurora on its drives, so whoever used it says yes. The steps for the others are BadBuilder's own layout: Aurora in `Apps/Aurora`, and the line `Default` in `launch.ini`. XeUnshackle reads that file and FreeMyXe does
  not. Made by hand like this, with ABadAvatar 1.3 and XeUnshackle 1.03, a drive has started Aurora on one of our consoles. The download is the release package of Aurora 0.7b.2 on its makers' own page.

## The pictures of Aurora

They are drawings, not photographs, for nobody could press Start from here; a menu drawn the same way lies within two pixels of its photograph. Whether Y in "Select Directory" takes the folder that is marked or the one that is open was not
seen. The page says to mark Halo 360 FPS and press Y, which is right in both cases: Aurora looks two folders deep and finds the game from the drive's top as well. It looks through a new folder by itself (its setting AutoScan is on from the start).

## What the page cannot see

A page is not told how a drive is formatted or how much room it has, so the page only names what is required:

- **FAT32.** It is what the drives we play from have, with an MBR partition table.
- **6 GB free.** The files take 1.9 GB. Halo keeps each level unpacked beside them once it has been played, 3.6 GB for all 24 (`source/cache/cache_files_windows.c`, the sizes of the places).

Aurora keeps its list of game folders by each drive's own number, so a drive cannot put itself on that list. That is why the player adds the folder once.

Each file is read back after it was written, but the computer may answer that out of its own memory: it shows that the writing went well, not that the drive is good. Opening the drive again after it was unplugged does show it: then every file is read from the drive itself, and a damaged one is written anew.

## What the page leaves out

- The first time a level is played, Halo unpacks it, which takes about a minute, longer on a slow drive.
- To bring a drive up to date, the player opens it with a newer installer; to repair it, with the same one. Only what is new or damaged is written, and saved games stay.
- Aurora takes the pictures out of `nxeart` only when it finds a game for the first time. Whoever has Halo in the list without them takes its folder out of Aurora's settings and adds it again; the saved games lie in the folder itself and stay.
- On the Xbox's own disk only `default.xex`, `halo_shaders.bin` and `nxeart` are pasted over the old ones. Pasting the whole folder can replace the saved games there with the drive's.

## Asking for something

The last screen asks for a subscription or a contribution. Microsoft's rules allow a page that asks for optional donations; the game itself has to stay free.

## Tests

    node --test "installer/tests/*.test.js"
    node installer/tests/browser.mjs <the installer> <disc image> <its maps> <a mounted FAT32 drive>

The first takes a few seconds and needs nothing of the game's. The second opens the file from the disk in Chromium, with Playwright, and makes the folder on the drive.

Not tried yet: the browser's own window for choosing a drive (no test can press its buttons), Linux, a European disc on the Xbox, a FAT32 drive with a GUID partition table in place of an MBR one, which the Xbox may not see, and copying the folder by hand in Aurora's File Manager.
