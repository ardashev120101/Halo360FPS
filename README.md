# Halo 360 FPS

Halo: Combat Evolved running at 60 FPS on Xbox 360. 

## Demo

[![Watch the demo on YouTube](files/images/demo.jpg)](https://www.youtube.com/watch?v=Zsdru5evWck)

## Easy Installer

1. [Download the installer](../../releases/latest/download/Halo-360-FPS-Installer.html), or take `Halo-360-FPS-Installer.html` out of this folder. 
2. Run the installer on a USB flash drive. Has to be formatted as MBR, FAT32, 8GB minimum free.
3. Put the USB drive into the Xbox 360 and start Halo from Aurora (or another dashboard). Enjoy!

<details>
<summary>Click the picture to see it bigger<br><picture><img src="files/images/installer.png" alt="The installer's six screens: start, is your Xbox unlocked, unlock your Xbox first, choose your Halo disc image, writing to the USB drive, start it in Aurora"></picture></summary>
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


## On the Shoulders of Giants...

- [OpenCE](https://github.com/OpenCommunityEdition/OpenCE), the Halo: Combat Evolved decompilation's port to PCs, phones and browsers. `files/game/` is that project, changed for this console.
- [Free60](https://github.com/Free60Project) and [libxenon](https://github.com/Free60Project/libxenon): this port was made on libxenon, and its drawing file is still in it. Without them nothing of this would run on an Xbox 360.
- [xsdk](https://github.com/xenosworks/xsdk): the game calls the Xbox's own system through it.
- What else is in it, with its licence: [files/CHANGES.md](files/CHANGES.md).

## Like the game?

[<img src="files/README/subscribe.png" height="42" alt="Subscribe">](https://www.youtube.com/@RuslanVideoFilms?sub_confirmation=1) &nbsp; [<img src="files/README/contribute.png" height="42" alt="Contribute">](https://venmo.com/u/RuslanVideoFilms)

Subscribe on YouTube, contribute to cover cloud AI and electricity costs of running multiple Xbox 360s to develop and test, or leave a Super Thanks on [any of my videos](https://www.youtube.com/@RuslanVideoFilms/videos).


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



## Microsoft's notice

Halo: Combat Evolved © Microsoft Corporation. Halo 360 FPS was created under Microsoft's "Game Content Usage Rules" using assets from Halo: Combat Evolved, and it is not endorsed by or affiliated with Microsoft.
The rules: https://www.xbox.com/en-US/developers/rules

## Licence

GNU Affero General Public License, version 3 ([LICENSE](LICENSE)), as OpenCE's. Parts of other projects keep their own ([files/CHANGES.md](files/CHANGES.md)). The sources, and how the game is built from them: [files/](files/README.md).
