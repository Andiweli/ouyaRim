# Original menu presentation

The converter reads the user's own Skyrim LE Interface BSA; the install is read-only. Generated OSKU files and
comparison images stay outside the repository. The first implementation uses the existing HUD file format and
renderer, including original glyph outlines, letter spacing, kerning and movie-space transforms.

Build and bake (choose a **new** output folder; never republish into another data set):

```sh
cmake --preset host
cmake --build --preset host -j 6
mkdir ~/OpenSK-Vita-data-menus-new
build/host/tools/oskc/osk-hud bake-menus \
  "$HOME/Library/Application Support/Steam/steamapps/common/Skyrim/Data" \
  "$HOME/OpenSK-Vita-data-menus-new/menus.osk"
ctest --test-dir build/host --output-on-failure
cmake --preset vita
cmake --build --preset vita -j 6
```

`osk-hud info`, `timeline`, and `actions` print evidence from the original movies. Rendered SWF canvases are
movie-data reconstructions, not screenshots of Skyrim. No original-game screenshot was supplied or invented.

Current assets are at `~/OpenSK-Vita-data-menus/menus.osk`; original movie inspection logs are alongside them.
Title movie reconstruction and emulator results go to `~/OpenSK-Vita-shots/menus/`.

## Hardware staging (lead only)

1. Install `build/vita/engine/app/OpenSKVita.vpk` using the lead's normal process.
2. Copy **only** `menus.osk` from the new output folder to the currently selected pak folder on the Vita.
   The pak folder is the path written in `ux0:data/opensk/data_root.txt` (with a trailing `/`), or
   `ux0:data/opensk/` when that file is absent. `menus.osk` is an OSKU art file, not an OSKP archive;
   do not add it to the mounted-pak list. If it is missing in the selected folder, the app also tries
   `ux0:data/opensk/menus.osk`.
3. For an isolated title check, add `ux0:data/opensk/menus_demo.txt` (any text). It forces the title even when
   autostart.txt exists. Do not run it with a route, intro, capture or race-menu trigger. Launch the app.
4. Check the lower-left Bethesda wordmark, the fixed selection arrow near (915,396), and the right-aligned
   title choices around the selected 18 px row near (761.2,397.2). Up/down must move the list around the fixed
   arrow; cross and circle must keep their previous actions. With no save, Continue stays dim and New Game is
   selected. Check title after quitting back from a running game too.
5. Compare menu frame time and UI image memory with the prior build on HARDWARE. Vita3K is a correctness check
   only. The bake contains no runtime vector work and the images upload at boot.
6. Remove the test-owned `menus_demo.txt`. To check the fallback, temporarily rename your new `menus.osk`
   in both lookup locations and relaunch; the existing rect/text menu must remain usable. Restore the new file.

No real-Vita operation is performed by the implementation agent.

## System tab

The verified system bake is `~/OpenSK-Vita-data-menus2/menus.osk` (2,642,560 bytes before tween additions).
START retains all nine actions. Save/load/settings use the authored quest_journal frame, category anchors,
slot/detail fields, checkbox and stepper artwork, with current engine values. Save thumbnails and world blur
are pending. The two other tab headings are presentation only; use the existing JOURNAL category for quests.

For capture-only checks, `menus_demo.txt` can contain `system`, `save`, `load`, `settings`, or `tour` (eight seconds
per system screen); otherwise it shows title. This hook suppresses intro/routes/capture input without changing
those trigger files. Remove the test-owned hook afterwards. The system tour never writes a save or settings.

Lead-only HARDWARE command (no routes/matrix, under the WiFi upload limit):

```sh
scripts/vita_auto.sh --no-matrix --no-routes --timeout 2 \
  --upload "$HOME/OpenSK-Vita-data-menus2/menus.osk" \
  --file menus_demo.txt=tour --tag menus_system
```

Then launch normally and exercise START navigation, saves, overwrite confirmation, loading and settings. See
BENCHMARK_RESULTS for the EMULATOR limitation and shot paths. No HARDWARE performance/appearance claim is made.

## Tween and Skills

Final combined title/system/tween data: `~/OpenSK-Vita-data-menus3/menus.osk`, **3,678,720 bytes** (well below the
64 MB WiFi upload cap). This supersedes menus2 for deployment. The tween uses tweenmenu.swf frame 10, its four
selection-state graphics, actual label transforms and typography, and the original bottom bar. See CONTROLS.md.

Items routes to the existing inventory, Magic to the existing live-world magic menu, and Map to the existing marker
map. Skills is a three-column list of all 18 skills in the journal frame.
- T-SKILLS: it shows the real levels and progress from `engine/game/skills.c`.
- The level meter in the tween bottom bar shows LEVEL N and its progress.
- The meter fill uses the `tween_meter_full` sprite (LevelProgressBar frame 0; the fill span is diffed against frame
  139 at bake time).
- The T-SKILLS bake is `~/OpenSK-Vita-data-skills/menus.osk`, 3,678,848 bytes. An older menus.osk without that sprite
  draws a rect meter.
- It is not Skyrim's constellation/perk screen.
- Still open: world blur, save thumbnails, and original inventory/magic/dialogue/map restyles.

Capture modes also accept `tween`, `skills`, and `tween-tour`. Any menus_demo mode writes run_done.txt after 32
seconds following app initialization (one tour). With autoexit.txt it then exits; without it, menus remain usable.
The automation script recognizes this self-ending trigger. Lead-only HARDWARE commands:

```sh
scripts/vita_auto.sh --no-matrix --no-routes --timeout 3 \
  --upload "$HOME/OpenSK-Vita-data-menus3/menus.osk" \
  --file menus_demo.txt=tour --tag menus_system
scripts/vita_auto.sh --no-matrix --no-routes --timeout 3 \
  --upload "$HOME/OpenSK-Vita-data-menus3/menus.osk" \
  --file menus_demo.txt=tween-tour --tag menus_tween
```

Inspect all four screens on the live device. Optionally add `--file shots.txt='<frame numbers>'`, choosing frames
from the measured device cadence (screens change every eight wall seconds). To put downloaded hardware screenshots
under the menu-only folder, prefix the command with `VITA_AUTO_SHOTS="$HOME/OpenSK-Vita-shots/menus"`. Then run manually without menus_demo.txt and check
SELECT tap, all four destinations, CIRCLE back, SELECT+L, hold inventory and the preserved START/save shortcuts.
Do not stage any `.osk` file in git. No hardware commands were run by the implementation agent.

## Packed movies

The game's own interface movies come as `.oswf` (`osk-hud swf`). Their pictures are unpacked, so the inventory screen is
2.8 MB to fetch from the card, most of the third of a second it took to appear (HARDWARE, 336 ms). `osk-oswz OUT_DIR
*.oswf` packs each into a `.oswz` about a ninth the size (an LZ4 block behind a 16 byte header, `osk/oswz.h`); the reader
thread unpacks it. The game takes `NAME.oswz` before `NAME.oswf`, so pack again after making a movie again. The gain on
the Vita is not measured yet.
