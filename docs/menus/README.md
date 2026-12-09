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
