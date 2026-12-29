# Halo 360 FPS

Halo: Combat Evolved running at 60 FPS on Xbox 360. 

## Demo

[![Watch the demo on YouTube](files/images/demo.jpg)](https://www.youtube.com/watch?v=Zsdru5evWck)

## Easy Installer

1. [Download the installer](../../releases/latest/download/Halo-360-FPS-Installer.html).
2. Run the installer on a USB flash drive. Has to be formatted as MBR, FAT32, 8GB minimum free.
3. Put the USB drive into the Xbox 360 and start Halo from Aurora (or another dashboard). Enjoy!

<details>
<summary>Expand/collapse<br><picture><img src="files/images/installer.png" alt="The installer's six screens: start, is your Xbox unlocked, unlock your Xbox first, choose your Halo disc image, writing to the USB drive, start it in Aurora"></picture></summary>
<picture><img src="files/images/installer-large.png" alt="The same six screens, larger"></picture>
</details>

**To run, your Xbox 360 needs to be jailbroken,** since this is custom code and not an official game. 


## Features

* Campaign
* Multiplayer
  * Local games against bots
  * Connects to [OpenCE](https://github.com/OpenCommunityEdition/OpenCE) network
* Settings
  * Custom controller layouts
  * Sound controls
  * Pausing during cut-scenes
  * Adjusting controller sensitivity in-game


## How it runs at 60 FPS

xbox 360 games of the day were coarsely multithreaded (Halo 3 ODST ran loop in one place, other logic on another) versus what's being done here is turning all game work into blocks and made thread-safe (a lot of cases to handle which makes sense why Microsoft didn't do that by hand, would take months/years without LLMs but now I can prompt high level and set up tests to aggressively unit/regression test.. )

I flipped some of the logic which I thought was a creative idea. instead of chasing dependent state, we "inflect" the relationship and for example instead of two aliens chasing to update player.health -10 -20 health *which could be thread un-safe*, they just send messages so regardless if -20 or -10 arrives first the player object itself reads the messages, handles them, the other objects just send, and the end result is the same

logic fixes like that throughout the game makes it possible to speed it up without changing the end result (something a lot of my prompting is aiming for, granted, I can't verify the whole game by hand, so virtually guaranteed some "slop" inside of it, currently am working on this for free so as a hobby, with more time (money) would go through stuff in more detail)

at least for the original game, porting OpenCE, the shaders were being read on the fly, my version translated them ahead of time and took out a huge chunk of processing necessary on the fly

latter optimizations, once fine-grained multithreading is done:
vector optimizations (only licensed dev kit had compiler necessary to optimize for the 4-wide vector instructions on 360) so designed (prompted) a script that looks for all instructions that can be safely vectorized without using official compiler - does 4 instructions at once instead of 1 by 1 so that's an easy 4x speedup in those instances, manual reordering of instructions post-compile to optimize for 360 architecture, gathering analytics high level then low level (code profiling first the high level stuff, then the functions, then actual CPU instructions and seeing what we're doing most frequently and prioritizing those for optimization)

very grueling, very tedious to do all of this by hand, but now I can just point an LLM to build profiling, testing tools in Docker. I spent a few days just simulating Halo CE tick by tick across a Macbook Pro, Macbook Air, Mac Mini, first had to design scripts that simulate the whole game (based on online videos), then simulated the heavy scenes, whole game run generated roughly 100GB in log files lmao

The plan was (1) Make it correct (2) Make it fast (3) Make it efficient. Various techniques applied at each step. many to-dos still open for #3, still a lot of wins left to be hand / found / fun trade-offs to argue with LLMs about..

### CPU

Six threads on three cores share the work. Thread 0 cuts it into small blocks, and whichever thread is free takes the next one.

<picture><img src="files/images/technical/scheduler_and_thread_loops.png" alt="The scheduler: thread 0 cuts the work into blocks in four stages (think, move, camera and walls, draw), and six threads on three cores each take the next ready block"></picture>

One frame, recorded on an Xbox 360:

<picture><img src="files/images/technical/cpu-scheduler-tick-diagram.png" alt="Timeline of one frame on six threads, 15.8 ms: characters think, objects and effects move, then the drawing is prepared and recorded"></picture>

### GPU

What isn’t shown isn't drawn:

<picture><img src="files/images/technical/gpu-drawing-less.png" alt="Not drawn: the sky behind a cliff, a character's legs behind a crate, and everything a moving light doesn't reach"></picture>

Textures, shaders and vertices are prepared while a level loads:

<picture><img src="files/images/technical/gpu-translating-ahead.png" alt="Before, textures, shaders and vertices held up frames during play; after, they are made ready while loading"></picture>


## On the Shoulders of Giants...

- [OpenCE](https://github.com/OpenCommunityEdition/OpenCE), the Halo: Combat Evolved decompilation's port to PCs, phones and browsers. `files/game/` is that project, changed for this console.
- [Free60](https://github.com/Free60Project) and [libxenon](https://github.com/Free60Project/libxenon): this port was made on libxenon, and its drawing file is still in it. Without them nothing of this would run on an Xbox 360.
- [xsdk](https://github.com/xenosworks/xsdk): the game calls the Xbox's own system through it.
- What else is in it, with its license: [files/CHANGES.md](files/CHANGES.md).


## To Do(s)

This game was built with the help of a Cloud LLM subscription. I did not have the time to pry apart all of its code - please don’t judge me on the output of certain functions, since I simply didn’t have the time to look at every line. I almost guarantee there are hardcoded gafs despite my best efforts.

Time-permitting, nice-to-haves:

* Xbox 360 Library - I spent a decent chunk of time arguing about system libraries and designing them (high level) without direct analysis of the code. There are a number of useful libraries for lib xenon that a cloud llm highlighted as having mistakes that we (purportedly) fixed - need to verify and share
  * I tried making the CPU scheduler reusable but right now it has a lot of halo hardcodings
  * same goes for controller wrapper, resolution functions we built for lib xenon, bunch of libraries, need to go through them all and document and review so it’s not embarrassing when they’re posted online on GitHub
  * Use this as a resume when it’s good enough (not embarrassing) to present to others
* Review other parts of codes for gafs
* Remove halo-specific references everywhere, make re-usable
* Reusable prompts to do this to other games ( there may be subsequent versions coming soon ;) of other games )
* Documentation
* Make 5.1 fast, added as toggle
* Test all interlaced resolutions (need to buy a capture card and test everything) incl. aspect ratios
* Online co-op from OpenCE, better OpenCE layout of multiplayer options
* Downloading and using custom resources on xbox 360
  * Where from, how, making it easy, how do people currently do it
* Explore clever methods of applying OpenCE patches
  * Idea: Once I review OpenCE updates and merge them into base game, game can see online updates and apply them to its build automatically behind a toggle (automatic updates) - pull builds from GitHub? Server? ($?)
* Mod support (hidden behind toggle in settings to keep menu clutter free unless folks want it)

## Like the game?

[<img src="files/README/subscribe.png" height="42" alt="Subscribe">](https://www.youtube.com/@RuslanVideoFilms?sub_confirmation=1) &nbsp; [<img src="files/README/contribute.png" height="42" alt="Contribute">](https://venmo.com/u/RuslanVideoFilms)

Subscribe on YouTube, contribute to cover cloud AI and electricity costs of running multiple Xbox 360s to develop and test, or leave a Super Thanks on [any of my videos](https://www.youtube.com/@RuslanVideoFilms/videos).

## Microsoft's notice

Halo: Combat Evolved © Microsoft Corporation. Halo 360 FPS was created under Microsoft's "Game Content Usage Rules" using assets from Halo: Combat Evolved, and it is not endorsed by or affiliated with Microsoft.
The rules: https://www.xbox.com/en-US/developers/rules

## License

GNU Affero General Public License, version 3 ([LICENSE](LICENSE)), as OpenCE's. Parts of other projects keep their own ([files/CHANGES.md](files/CHANGES.md)). The sources, and how the game is built from them: [files/](files/README.md).
