# ouyaRim

*The Elder Scrolls V: Skyrim* on the **[OUYA](https://en.wikipedia.org/wiki/Ouya)** (Android 4.1, Tegra 3). It is a port of
[OpenSK-Vita](https://github.com/j-w-i/OpenSK-Vita), a Skyrim engine written from scratch for the PlayStation Vita, and plays
your own copy of the game at 960 x 544.

![OS](https://img.shields.io/badge/Android%204.1.2-green)
![Architecture](https://img.shields.io/badge/architecture-32bit-orange.svg)
![AI](https://img.shields.io/badge/AI-assisted%20coding-6e7781)
![Controller](https://img.shields.io/badge/Controls-Gamepad-blueviolet)

[![Support via PayPal](https://img.shields.io/badge/Support%20via-PayPal-0070BA?logo=paypal&logoColor=white)](https://paypal.me/andiweli)
[![Join The Lair on Discord](https://img.shields.io/badge/Discord-The%20Lair-5865F2?logo=discord&logoColor=white)](https://discord.gg/AB3WVBqD5G)

> [!IMPORTANT]
> **You need your own copy of Skyrim.** Nothing here contains the game's files, and what the converter makes from yours is
> for you alone: please don't share it. ouyaRim is an unofficial fan project, not affiliated with or endorsed by Bethesda
> Softworks or ZeniMax Media.

![Riverwood on the OUYA](docs/ouya/riverwood.jpg)

## Where it stands

The engine runs natively on the OUYA, with a new OpenGL ES 2.0 renderer in place of the Vita's own graphics library.

| Part | State |
|---|---|
| Main menu, new game with the whole intro, character creation | Works |
| Walking around, houses and inns, menus | Works |
| Saving, autosaves, loading | Works |
| Music, voices, sounds | Works |
| Windmills, water wheels, flags, clouds | Move as in the original game or close to it |
| German game data | Works, with its umlauts |
| Dawnguard, Hearthfire and Dragonborn (new in 1.5.0) | Built in: convert the game data again. Little tested on the OUYA |
| The OUYA's O, U, Y and A in the menus | Works |
| Rain, snow, blood | Built in, little tested |
| Horses, finishing moves, werewolves, effects of spells on bodies (new in 1.1.0) | Built in, little tested |
| Shadows of people and animals, with what they wear and carry (since 1.4.0a) | Work, off by default: Settings > Performance. About 2 frames a second slower in Riverwood |
| Clouds around the mountains (new in 1.3.0, need its game data) | Work. They cost 2 to 4 frames a second: Settings > Performance switches them off |
| Shadows of buildings, trees and rocks (new in 1.3.0a) | Work, off by default: Settings > Performance. About 3 frames a second slower in Riverwood |
| Shiny surfaces, the picture of the local map | Missing |
| Fighting, quests, playing for hours | Little tested on the OUYA |

## Speed

Measured on the OUYA with shadows off: Riverwood and the Whiterun stables with 1.1.0, the others with a test version of 1.0.

| Place | Frames a second |
|---|---|
| Windmill near Solitude | 56 to 60 |
| Houses and inns | 30 to 55 |
| Windmill near Whiterun | about 41 |
| Riverwood | about 31 |
| Whiterun stables | about 34 |
| Helgen, the crowd at the execution | about 20 |

## Preparing the game data

The OUYA can't read Skyrim as it is installed. The **ouyaRim-Converter** turns your copy into the folder `ouyaRim` for the USB drive. It does so
once, on a Windows PC.

You need Windows 10 or 11 (64-bit), Skyrim from Steam, about 20 GB of free space while it works, and a USB drive with 10 GB free, or 7.5 GB
without the add-ons.

| Your Skyrim | |
|---|---|
| The game of 2011, with or without add-ons, Legendary Edition | Works |
| Special Edition, Anniversary Edition | Works. It gives the same game: the pictures get the size of 2011, and the Creation Club is left out |

1. **Download** `ouyaRim-Converter-<version>.zip` from the [latest release](https://github.com/Andiweli/ouyaRim/releases/latest) and unpack it
   completely.
2. **Double-click** `ouyaRim-Converter.bat`. If Windows says that it protected your PC, choose **More info**, then **Run anyway**: the programs
   are not signed.
3. **Answer the questions** with a number, or press Enter for the suggested answer:
   - *Do you want the add-ons?* Dawnguard, Hearthfire and Dragonborn take about 2.5 GB. Asked only if you have them
   - *Do you want the voices of all people?* They take 2.8 GB, or 3.4 GB with the add-ons. Without them most people outside Riverwood and
     Whiterun are silent, but the subtitles are there
   - *Which Skyrim? Which language?* Asked only if you have more than one
4. **Wait**, from a few minutes to half an hour. You can close the window at any time: the next start goes on where it stopped.
5. **Copy the finished folder `ouyaRim` to the top level of the USB drive**, not into another folder. The `.osk`, `.oswf` and `.oswz` files lie
   directly in it:

   ```
   USB drive
   └── ouyaRim
       ├── meshes.osk
       ├── textures.osk
       └── ...
   ```

6. **Plug the drive into the OUYA** and leave it there: the game reads from it all the time. Saves are kept on it too.

> [!IMPORTANT]
> **Is there a folder `ouyaRim` on the drive already?** Copy into it and keep its folder `saves`: your saved games are in there. A saved game
> made with an add-on needs that add-on from then on.

**A new version of the converter:** unpack it over the old one and start it again. Only what has changed is made anew, and the folder
`ouyaRim-new-only` then holds just the files to replace on the drive.

**It needs [ffmpeg](https://ffmpeg.org)** for music, voices and the film with the logo before the title. If ffmpeg is missing, the converter
offers to let Windows install it. Any button skips the film, and without the file `intro.mp4` the game starts without it.

**Programs are missing in `bin`?** Then your virus scanner has taken them away. `ReadMe.txt` in the download says what to do.

**No Windows PC?** On a Mac, the [converter of OpenSK-Vita](https://github.com/j-w-i/OpenSK-Vita/releases/latest) makes the same files: choose
**Convert**, leave out the step that copies to the Vita, and rename the folder `OpenSK-Vita-install` to `ouyaRim`.
[docs/INSTALL.md](docs/INSTALL.md) is its guide.

## Installing the game

1. Download the `ouyaRim` APK from the [latest release](https://github.com/Andiweli/ouyaRim/releases/latest).
2. Install it on the OUYA: open it there in a file manager, or run `adb install` from a computer.
3. Plug in the USB drive with the game data and start the game. The first start can take a while.

## Controls

![A menu with the OUYA's buttons](docs/ouya/menu.jpg)

| Button | |
|---|---|
| Left stick, right stick | Walk, look |
| O | Use, talk, open, choose |
| A | Hold: sprint. In menus: back |
| U | Draw or put away the weapon. Hold: shout |
| Y | Jump |
| L1 | Hold: sprint |
| R1 | Shout. Hold it for more words |
| L2, R2 | Left hand or block, right hand or attack |
| D-pad up, down | Favorites, sneak |
| D-pad left | First or third person. Hold, with the right stick: camera nearer or farther |
| L3 | Skills, magic, items and map. Hold: inventory |
| D-pad right, or L3 + Y | Wait. To sleep, press O on a bed that belongs to nobody else |
| R3 or OUYA button | Journal: quests, save, load, settings |
| L2 + R3, R2 + R3 | Quick save, quick load |

In menus L1 and L2 do the same, and so do R1 and R2.

![Whiterun on the OUYA](docs/ouya/whiterun.jpg)

## Building

You need a JDK 17 or newer (Android Studio brings one), the Android SDK with NDK 21.4.7075529 and CMake 3.18.1, and
`ANDROID_HOME` set to the SDK. In Android Studio, open the `android` folder and choose Build > Generate Signed App Bundle or APK.
From the command line, signed with the debug key:

```
cd android
gradlew assembleRelease
```

That APK lands in `android/app/build/outputs/apk/release`.

## What is in this repository

This is a fork of OpenSK-Vita.

- **`android`** is the whole OUYA port. Its own part (the OpenGL ES 2.0 renderer, sound, controller) is in
  `android/app/src/main/cpp/android`; `android/app/src/main/cpp/opensk` is a changed copy of OpenSK-Vita's engine, without what
  only the Vita needs.
- **`android/pc`** is the ouyaRim-Converter: its questions, and `package.sh`, which packs it from OpenSK-Vita's Windows release. The
  programs that convert are OpenSK-Vita's own, unchanged.
- **Everything else** is OpenSK-Vita 1.5.0 as it was, with the converter. Its own
  [README](https://github.com/j-w-i/OpenSK-Vita/blob/v1.5.0/README.md) tells how it works and how to build it for the Vita.

What changed: [CHANGELOG.md](CHANGELOG.md).

## Fixes for OpenSK-Vita

Some faults found while making the port were the Vita's as well. These fixes are part of OpenSK-Vita since 1.1.0:

| Fix | Pull request |
|---|---|
| German voices can be converted | [OpenSK-Vita #138](https://github.com/j-w-i/OpenSK-Vita/pull/138) |
| Voices go with the person who speaks | [OpenSK-Vita #139](https://github.com/j-w-i/OpenSK-Vita/pull/139) |
| Windmills and water wheels turn, flags and banners sway | [OpenSK-Vita #141](https://github.com/j-w-i/OpenSK-Vita/pull/141) |
| Clouds drift at the original game's speed | [OpenSK-Vita #142](https://github.com/j-w-i/OpenSK-Vita/pull/142) |
| Shrubs and grass stay until the camera is almost in them | [OpenSK-Vita #146](https://github.com/j-w-i/OpenSK-Vita/pull/146) |
| A Shadows switch in the display settings | [OpenSK-Vita #147](https://github.com/j-w-i/OpenSK-Vita/pull/147) |

Part of OpenSK-Vita since 1.2.0:

| Fix | Pull request |
|---|---|
| The wheels of the carts in the opening turn | [OpenSK-Vita #169](https://github.com/j-w-i/OpenSK-Vita/pull/169) |
| Things on loading screens stand upright, both sticks turn them | [OpenSK-Vita #170](https://github.com/j-w-i/OpenSK-Vita/pull/170) |
| Ulfric wears his gag in the opening (game and converter) | [OpenSK-Vita #171](https://github.com/j-w-i/OpenSK-Vita/pull/171) |
| Distant mountains keep their cliffs and their snow (converter) | [OpenSK-Vita #172](https://github.com/j-w-i/OpenSK-Vita/pull/172) |

Part of OpenSK-Vita since 1.3.0:

| Fix | Pull request |
|---|---|
| The pick turns in the keyhole | [OpenSK-Vita #185](https://github.com/j-w-i/OpenSK-Vita/pull/185) |
| No gaps between wall, floor and ceiling pieces at a distance | [OpenSK-Vita #186](https://github.com/j-w-i/OpenSK-Vita/pull/186) |
| The dead lie there when a room comes into view | [OpenSK-Vita #187](https://github.com/j-w-i/OpenSK-Vita/pull/187) |
| The claw goes into the keyhole, turns and is gone | [OpenSK-Vita #188](https://github.com/j-w-i/OpenSK-Vita/pull/188) |

Part of OpenSK-Vita since 1.4.0:

| Fix | Pull request |
|---|---|
| People stay on the floor and inside their room | [OpenSK-Vita #203](https://github.com/j-w-i/OpenSK-Vita/pull/203) |
| An open claw door is offered no more | [OpenSK-Vita #204](https://github.com/j-w-i/OpenSK-Vita/pull/204) |
| Distant houses have no black plates | [OpenSK-Vita #205](https://github.com/j-w-i/OpenSK-Vita/pull/205) |
| The shadow of a windmill's sails turns with them | [OpenSK-Vita #206](https://github.com/j-w-i/OpenSK-Vita/pull/206) |
| A discovered place is told of | [OpenSK-Vita #207](https://github.com/j-w-i/OpenSK-Vita/pull/207) |
| Shields, weapons, heads and hair of distant people stay as long as the body does | [OpenSK-Vita #211](https://github.com/j-w-i/OpenSK-Vita/pull/211) |
| Two reads of one entry no longer share their bytes | [OpenSK-Vita #212](https://github.com/j-w-i/OpenSK-Vita/pull/212) |
| A picture of the world for each save | [OpenSK-Vita #216](https://github.com/j-w-i/OpenSK-Vita/pull/216) |
| The pick stays in the keyhole when the lock turns | [OpenSK-Vita #217](https://github.com/j-w-i/OpenSK-Vita/pull/217) |

![The open country on the OUYA](docs/ouya/wilds.jpg)

## Credits and license

- [OpenSK-Vita](https://github.com/j-w-i/OpenSK-Vita) by j-w-i: the engine and the converter this is built on. Its author can
  be [sponsored on GitHub](https://github.com/sponsors/j-w-i).
- [OpenSky](https://github.com/jjgroenendijk/opensky), where the speed of the original game's clouds was worked out.
- ShadowForge, by the author of OpenSK-Vita, for the shadows (`third_party/shadowforge`).
- [meshoptimizer](https://github.com/zeux/meshoptimizer) by Arseny Kapoulkine, in the converter only (`third_party/meshoptimizer`,
  [MIT](third_party/meshoptimizer/LICENSE.md)), and [stb_truetype](https://github.com/nothings/stb) by Sean Barrett
  (`third_party/stb`, [MIT](third_party/stb/LICENSE.txt)).

[MIT license](LICENSE), as OpenSK-Vita. This is a modified version: the OUYA port was made in December 2026 by Andiweli. Code in
`third_party` keeps its own license. The license covers the code only. It grants no rights to Skyrim, its files, its names or its
artwork, which belong to Bethesda, and that includes what the pictures on this page show.

See also [ouyaWind](https://github.com/Andiweli/ouyaWind): Morrowind on the OUYA.
