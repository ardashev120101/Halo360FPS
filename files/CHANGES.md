# What was changed, and what else is in here

`game/` is OpenCE (https://github.com/OpenCommunityEdition/OpenCE), licensed under the GNU Affero General Public License, version 3. It was changed from 25 November 2026 on, for the Xbox 360: the layer between the game and the console (`xbox360/`), the game's
work spread over the console's six hardware threads, its drawing handed to the graphics chip directly, menus of its own, and mends of what went wrong on the way. What OpenCE has for other machines was left out, and its files were put into
folders by what they do. Our changes stand under the same licence.

| What | Where | Licence |
|---|---|---|
| xsdk | `libraries/xsdk/`, unchanged; how `xbox360/graphics/television.c` sets the display is from its pull requests 11, 25 and 30, by jessenic | MIT; what it holds of libxenon and Xenia: BSD (`libraries/xsdk/THIRD_PARTY_NOTICES.md`) |
| libxenon (Free60) | `libraries/libxenon/`, unchanged: seven of its files are in the game, and two parts that come with its compiler | BSD, three clauses (`libraries/libxenon/libxenon/LICENSE`); the letters of its console, which our page of words shows, come from Linux: GNU General Public License |
| lwIP | `libraries/libxenon/libxenon/drivers/lwip/` | BSD, as its sources say |
| newlib | the C library, twice: with each of the two compilers | its own, most of it BSD (`licenses/`) |
| Overpass, the font of the numbers over the picture | `xbox360/overlay/made/sys_font_data.h`, `game/assets/fonts/` | SIL Open Font License |
| The other libraries | `libraries/` | each its own, in its folder |
| The pictures | `game/assets/` | `game/AUTHORS.md` |
