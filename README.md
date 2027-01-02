# TRR Mod: Map

A map and a minimap for **Tomb Raider I-III Remastered** that fill in as Lara explores. Levers, doors, items, traps, vehicles and the enemies in
sight are marked, you can drop your own pins, and the map is kept with each saved game. Secrets stay hidden unless you ask for them. Requires
[TRR Mod: Loader](https://github.com/trr-mod/loader).

<p align="center"><img src="docs/game.gif" width="886" alt="Lara dives and swims in Antarctica while the minimap fills in, then the map is opened, with the new and with the classic graphics side by side"></p>

Version 1.2.0. For the Steam and GOG versions of the game on Windows (Steam build 25209630, GOG build 60089001912254513), and for
the Gold Edition 1.5.3 installed over either. Other versions, such as the one from the Epic Games Store, are not supported yet.

**[Download](https://github.com/trr-mod/map/releases/latest)** · [Install](#install) · [Using the map](#using-the-map) · [Reading the map](#reading-the-map) · [Saved games](#the-map-and-your-saved-games)

## What it does

- **Only what Lara has seen.** The floor appears as she sees it; walls, high floors and low ceilings block her view.
- **A minimap** in the corner you choose, turning with the camera.
- **Everything useful is marked:** levers, doors, keyholes, items, pushable blocks, vehicles, traps, climbable walls. Anything you can use right
  now glows.
- **Enemies and allies** that are in sight.
- **Your own pins**, to remember a place.
- **A map for each saved game:** load one, and the map goes back to how it was at that point.
- **Secrets stay secret** unless you ask for them.
- **A switch for each kind of sign**, so the map shows only what you want.

<p align="center"><img src="docs/jungle.png" width="800" alt="The map in the Jungle: levers, doors, a pushable block, water and a wall to climb"></p>

<p align="center"><img src="docs/walk.gif" width="800" alt="The map of St. Francis' Folly filling in as Lara walks"></p>

<p align="center"><img src="docs/minimap.gif" width="886" alt="The minimap turning with Lara in Tibetan Foothills; the red drop is an eagle"></p>

## Install

You need [TRR Mod: Loader](https://github.com/trr-mod/loader) **1.1.0 or later** installed first (**1.2.0 or later** with the Gold Edition). The steps are the same for Steam, GOG and the Gold Edition. With the game closed:

1. Download the zip from [Releases](https://github.com/trr-mod/map/releases/latest) and extract it anywhere outside the game's folder.
2. Copy the contents of `dist\1` into the game's folder `1` for Tomb Raider I, `dist\2` into `2` for II and `dist\3` into `3` for III. You only
   need to do this for the games you play. `map.dll` ends up in their `mods` folder.
3. Start the game, press **F11**, open **Loader and mods** and switch on `map.dll`.
4. Restart the game.

| | |
|---|---|
| **Update** | With the game closed, copy the new `map.dll` over the old one in each `mods` folder. Your settings are kept. If you are coming from 1.0.0, update the loader to 1.1.0 first. |
| **Switch it off** | Press F11, open **Loader and mods**, switch off `map.dll` and restart the game. |
| **Uninstall** | With the game closed, delete `map.dll` from the `mods` folders. Your settings are in `mods\map.ini` and your maps in the folder `mods\map`: delete them too if you do not want to keep them. Your saved games are not changed. |

## Using the map

| | Keyboard and mouse | Controller |
|---|---|---|
| Open and close | M (Esc also closes it) | *Open the map* in the menu, or a button you choose there; B closes it |
| Move | drag with the mouse, W A S D or the arrow keys | left stick |
| Zoom | mouse wheel, + / - or E / Q | LT / RT |
| Go up or down a storey | Page Up / Page Down, or Shift + wheel | RB / LB |
| Back to Lara | right click, Space or C | A |
| Place a pin, or change its symbol | P or Enter | X |
| Remove a pin | Delete or Backspace | Y |

The game is paused while the map is open. The minimap stays on screen while you play.

On the **Map** page of the menu (F11) you can change:

- the key that opens the map, and a key that shows or hides the minimap;
- *View range*, how far Lara sees: 6 blocks by default, from 1 to 20;
- a switch for each kind of sign: markers, items, pushable blocks, walls to climb, dangers, secrets, vehicles, letters and arrows, enemies and
  allies, your pins;
- for the minimap: on or off, the corner, the size, the area shown, and whether it turns with the camera.

<p align="center"><img src="docs/menu.png" width="430" alt="The map's page in the menu"></p>

**Storeys.** The map opens on the storey Lara is on. If she has seen others, the one you are looking at is written under the title: +1 is the first
above hers, -1 the first below. The minimap always shows hers.

**Pins.** A pin is placed at the centre of the map. Press the same key again on a pin to change its symbol: **?** come back later, **!** be careful, **✓** done,
**×** nothing here. Each level holds up to 100 pins. On the minimap, pins with ? and ! have an arrow at the edge when they are too far away to be shown.

## Reading the map

The legend at the bottom left names the signs on the map, levers and doors included.

Light lines are walls, dark lines are changes of height. The higher a floor, the lighter it is; storeys far from Lara's fade away.

| Colour of a floor | |
|---|---|
| Sand | Lara walks on it |
| Greyish sand with an arrow | a slope: she slides where the arrow points |
| Light blue | shallow water or a swamp, where she wades |
| Dark blue | water where she swims; arrows show where a current takes her |
| Red | it kills her at once: lava, but also the rapids of Madubu Gorge |
| Purple | spikes: they kill her if she falls on them |
| Gold with an **S** | a secret still to be found (off by default) |
| Black | a hole |
| Dark brown | the ceiling is too low for her |

<p align="center"><img src="docs/rapids.png" width="800" alt="Madubu Gorge: currents, deadly rapids and shallow water"></p>

| Sign | |
|---|---|
| Red drop | an enemy in sight, pointing the way it faces; on the minimap, an arrow at the edge if it is too far away to be shown |
| Green drop with a light dot | an ally in sight |
| **T** | a trap that stays in its place |
| Square stone with four arrows | a pushable block; the map follows it when Lara moves it |
| Green rungs | a wall she can climb (II and III) |
| Green bars across a floor | a ceiling she can swing from (III) |
| Light frame | a trapdoor: light when shut, green when open |
| Steering wheel | a vehicle, where Lara left it (II and III) |
| Square symbols | keys, puzzle pieces, weapons, medipacks, ammo and flares not picked up yet |
| Star | a secret of Tomb Raider II, a dragon (off by default) |

<details>
<summary><b>The finer points</b></summary>

- **Secrets** could be given away before you find them, so they are off until you switch on *Secrets*. Even then they are shown only once Lara
  has seen the place.
- **Enemies and allies** are those that Lara or the camera has in sight, up to 20 blocks away: not behind a wall or a shut door, and not those
  that have not woken up yet, such as statues that come to life. They stay on the map for one second after they go out of sight.
- **Allies** are the monks of II, until Lara hurts one. In III they are the soldiers of Crash Site, the prisoners and the guards with
  flamethrowers, each until she hurts them (the guards are enemies in Meteorite Cavern and in New Game+). Winston is an ally in both. There are
  no allies in I.
- **Traps**: the T is on the floor below the trap and goes away when the trap is spent, or while something switches it off. Boulders, advancing
  walls and other things that move do not have one. *Dangers* switches off these signs too, together with the red and purple floors.
- **One sign for each floor**: first the S, then the T, then the arrow. *Letters and arrows* hides them all and leaves the colours.
- **Bridges** are shown when Lara is as high as they are or higher; from below you see what is under them.
- **Water in I** is always dark blue, because there Lara also swims in shallow water.
- With the classic graphics the texts are in the game's original font.

</details>

## The map and your saved games

Each saved game has its own map. When you load one, also after Lara dies, the map goes back to how it was at that save, pins included: what you
explored since then is lost, like everything else. A new game, or a level you restart, begins with an empty map and leaves the other maps alone.

**Your saved games are only read, never changed.** The maps are the mod's own files, in `mods\map`, one for each saved game. When a saved game is
deleted, its map is set aside and removed after 90 days.

## Languages

The mod is available in the game's 20 languages and follows the one chosen in the game's options. The translations have not been reviewed by
native speakers yet: corrections are welcome.

## For developers

<details>
<summary><b>Building</b></summary>

All you need is PowerShell 7.

    .\build.ps1          # makes map.dll in dist\1\mods, dist\2\mods and dist\3\mods
    .\build.ps1 -Test    # makes it and runs the tests

The first time, the compiler is downloaded into `.toolchain\` (about 180 MB, 700 on disk). It installs nothing: to get rid of it, delete the folder.

The loader's repository is not needed to build. If it is beside this one, in a folder called exactly `tr-mod-loader`, its compiler is used when it
already has it, and once it is built the tests that need it run too:

    git clone https://github.com/trr-mod/loader tr-mod-loader

The tests try the map on some real levels of each game (the pictures end up in `build\run-...`) and compare the floors of all the levels
with those the game itself works out. The game's folder is only read. What needs the game is skipped if it is not there.

`sdk\` is a copy of the loader's. To update it, with the two repositories side by side: `.\tools\update-sdk.ps1`. A mod built with a newer SDK than
the loader installed does not start, and the menu says so.

</details>

<details>
<summary><b>Translations</b></summary>

The texts are in English in the code; the translations are in `lang\`, a file for each language with lines `English = translation`. They are put into
the DLL when building, and `build.ps1` checks that they match the code.

</details>

<details>
<summary><b>Publishing a version</b></summary>

1. Change the version in `src\map.cpp` (`TRML_MOD`), in `src\map.rc` (twice) and in this README ("Version ..."). If they differ, `build.ps1`
   stops and says so.
2. Try it with `.\build.ps1 -Test` and in the game: GitHub does not have the game, so there the tests that need it are skipped.
3. Commit, and push to `main`.

GitHub then builds it, runs the other tests and publishes the version on the Releases page, with the tag `v<version>`, the zip of `dist` and the
commits since the last version. A push that does not change the version publishes nothing. `.\tools\package.ps1` makes the same zip here, in `build\`.

</details>

<details>
<summary><b>Folders</b></summary>

| | |
|---|---|
| `src` | the mod; the addresses of the games are in `games.h` |
| `lang` | the translations |
| `sdk` | the interface with the loader |
| `tests` | the tests |
| `tools` | the compiler, the check of the translations, the version and the zip, `update-sdk.ps1` |
| `docs` | the pictures of this page |

</details>

## Credits

This mod is built on the map and the minimap of [Tomb Raider Remastered Remastered](https://github.com/linerec/tr1-remastered-remastered) by
[linerec](https://github.com/linerec), which were written for Tomb Raider I. Here that base is extended, to Tomb Raider II and III as well, and
made into a stand-alone mod. The addresses of Tomb Raider I come from that project too. Thank you for publishing it as open source!

## Licence

[MIT](LICENSE). Not affiliated with or endorsed by the publishers and developers of the game.
