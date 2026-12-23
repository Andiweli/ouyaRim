# ouyaRim

*The Elder Scrolls V: Skyrim* on the **[OUYA](https://en.wikipedia.org/wiki/Ouya)** (Android 4.1, Tegra 3). It is a port of
[OpenSK-Vita](https://github.com/j-w-i/OpenSK-Vita), a Skyrim engine written from scratch for the PlayStation Vita, and plays
your own copy of the game at 960 x 544.

![OS](https://img.shields.io/badge/Android%204.1.2-green)
![Architecture](https://img.shields.io/badge/architecture-32-orange.svg)
![AI](https://img.shields.io/badge/AI-assisted%20coding-6e7781)
![Controller](https://img.shields.io/badge/Controls-Gamepad-blueviolet)
![Status](https://img.shields.io/badge/status-in%20development-yellow)

<!-- until the license is settled: [![Support via PayPal](https://img.shields.io/badge/Support%20via-PayPal-0070BA?logo=paypal&logoColor=white)](https://paypal.me/andiweli) -->

> [!IMPORTANT]
> **There is nothing to download yet.** ouyaRim runs on a real OUYA, but it is still a test version, and neither the app nor
> the OUYA's part of the code is in this repository. What is here so far is told under
> [What is in this repository](#what-is-in-this-repository).

> [!IMPORTANT]
> **You need your own copy of Skyrim.** Nothing here contains the game's files, and what the converter makes from yours is
> for you alone: please don't share it. ouyaRim is an unofficial fan project, not affiliated with or endorsed by Bethesda
> Softworks or ZeniMax Media.

## Where it stands

The engine runs natively on the OUYA, with a new OpenGL ES 2.0 renderer in place of the Vita's own graphics library.

| Part | State |
|---|---|
| Main menu, new game with the whole intro, character creation | Works |
| Walking around, houses and inns, menus | Works |
| Saving, autosaves, loading | Works |
| Music, voices, sounds | Works |
| Windmills, water wheels, flags, clouds | Move as in the original game or close to it |
| German game data | Starts and shows German text with its umlauts, being tested |
| The OUYA's O, U, Y and A in the menus | Built in, being tested |
| Rain, snow, blood | Built in, not tested yet |
| Shadows, shiny surfaces, the picture of the local map | Missing |
| Fighting, quests, playing for hours | Not tested on the OUYA yet |

## Speed

Measured on the OUYA with a test version. More speed in full scenes is being worked on.

| Place | Frames a second |
|---|---|
| Windmill near Solitude | 56 to 60 |
| Houses and inns | 30 to 55 |
| Windmill near Whiterun | about 41 |
| Riverwood | 22 to 38, depending on the view |
| Helgen, the crowd at the execution | about 20 |

## Preparing the game data

*For later: without the app the data is of no use on the OUYA.*

The OUYA can't read Skyrim as it is installed: a computer converts it once. The **converter of OpenSK-Vita 1.0.0** is used,
and the English data it makes works on the OUYA as it is.

You need a Windows PC or a Mac, the **2011** Skyrim installed with Steam (the Special Edition does not work), about 17 GB of
free space while it works, and a USB drive with 7 GB free.

1. **Download the converter:** `OpenSK-Vita-1.0.0-windows.zip` or `OpenSK-Vita-1.0.0-macos.zip` from
   [OpenSK-Vita 1.0.0](https://github.com/j-w-i/OpenSK-Vita/releases/tag/v1.0.0). The `.vpk` there is for the Vita: you
   don't need it.
2. **Unzip it completely** and start `Install OpenSK-Vita.bat` (Mac: `Install OpenSK-Vita.command`).
3. **Choose Convert.** It finds Skyrim in Steam's folders, and only reads it. The last stage, the visibility of the walled
   cities, takes one to two hours more and is optional. Leave out the step that copies to the Vita.
4. **Rename the folder it makes from `OpenSK-Vita-install` to `ouyaRim`.**
5. **Copy `ouyaRim` to the top level of the USB drive**, not into another folder. The `.osk`, `.oswf` and `.oswz` files lie
   directly in it:

   ```
   USB drive
   └── ouyaRim
       ├── meshes.osk
       ├── textures.osk
       └── ...
   ```

6. **Plug the drive into the OUYA** and leave it there: the game reads from it all the time.

**German Skyrim:** the converter of 1.0.0 stops at the German voices. A fix is offered to OpenSK-Vita, see
[below](#what-is-in-this-repository).

[docs/INSTALL.md](docs/INSTALL.md) is OpenSK-Vita's own guide for the converter, with help for when something goes wrong. Its
steps for the Vita don't apply here.

## Controls

| Button | |
|---|---|
| Left stick, right stick | Walk, look |
| O | Use, talk, open, choose |
| A | Hold: sprint. In menus: back |
| U | Draw or put away the weapon. Hold: shout |
| Y | Jump |
| L1, R1 | Left hand or block, right hand or attack |
| D-pad up, down | Favorites, sneak |
| D-pad left | First or third person. Hold, with the right stick: camera nearer or farther |
| L3 | Skills, magic, items and map. Hold: inventory |
| L3 + Y | Wait |
| R3 or OUYA button | Journal: quests, save, load, settings |
| L1 + R3, R1 + R3 | Quick save, quick load |

## What is in this repository

This is a fork of OpenSK-Vita. The `main` branch is its version 1.0.0 with this page in place of its own
[README](https://github.com/j-w-i/OpenSK-Vita/blob/v1.0.0/README.md), which tells how the engine and the converter work and
how to build them for the Vita.

Some faults found while making the port are the Vita's as well. Their fixes are offered to OpenSK-Vita, each from a branch
here:

| Fix | Pull request |
|---|---|
| German voices can be converted | [OpenSK-Vita #138](https://github.com/j-w-i/OpenSK-Vita/pull/138) |
| Voices go with the person who speaks | [OpenSK-Vita #139](https://github.com/j-w-i/OpenSK-Vita/pull/139) |
| Windmills and water wheels turn, flags and banners sway | [OpenSK-Vita #141](https://github.com/j-w-i/OpenSK-Vita/pull/141) |
| Clouds drift at the original game's speed | [OpenSK-Vita #142](https://github.com/j-w-i/OpenSK-Vita/pull/142) |

## Credits and license

- [OpenSK-Vita](https://github.com/j-w-i/OpenSK-Vita) by j-w-i: the engine and the converter this is built on. Its author can
  be [sponsored on GitHub](https://github.com/sponsors/j-w-i).
- [OpenSky](https://github.com/jjgroenendijk/opensky), where the speed of the original game's clouds was worked out.
- [meshoptimizer](https://github.com/zeux/meshoptimizer) (`third_party`, MIT).

OpenSK-Vita has not named a license so far, and its author has been [asked](https://github.com/j-w-i/OpenSK-Vita/issues/136).
Until that is settled, this repository names none either, and nothing here grants rights to OpenSK-Vita's code, to Skyrim or
to its artwork.

See also [ouyaWind](https://github.com/Andiweli/ouyaWind): Morrowind on the OUYA.
