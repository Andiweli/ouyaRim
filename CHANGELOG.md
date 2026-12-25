# ouyaRim changelog

## 1.0.1

- Waiting has its own button: D-pad right (L3 + Y still works). Sleeping is as before: O on a bed that belongs to nobody else.

## 1.0

- First version of OpenSK-Vita running natively on the OUYA (Android 4.1, Tegra 3) with a new OpenGL ES 2.0 renderer.
- Main menu, new game with the full intro, character creation, walking, menus, saving, autosaves and loading work.
- Distant land no longer covers the ground near the player.
- Much higher frame rate: texture wrap modes are no longer switched while drawing, less data per object, cheaper distant objects, simpler models for people far away.
- Fixed heavily crackling, rumbling sound: audio blocks were overwritten while they were still playing, and the sound queue was too short.
- Voices now follow the speaking person instead of staying where the line began.
- German letters (ä ö ü ß) no longer swallow the letters after them in dialogue and subtitles.
- Windmills and water wheels turn, flags and banners sway in the wind (no measurable frame rate cost).
- Clouds drift ten times slower, at the speed of the original game.
- Prompts and messages of the engine itself (Use, Talk, Open, menu questions) follow the language of the game data.
- The app is called "Skyrim" in the OUYA launcher.
- Menus and prompts show the OUYA buttons (O, U, Y, A) instead of the PlayStation symbols.
- Saves are kept on the USB drive next to the game data; existing saves are copied there on the first start.
- The first-person arm is no longer cut open when drawing, swinging or sheathing a weapon.
- Rain and snow are drawn, and hits leave blood marks on the ground.
- Higher and steadier frame rate outdoors: still objects that look alike are drawn together, fog and light cost less per vertex, and drawing runs on its own thread.
- Swimming: the player and other characters swim in lakes and rivers instead of walking on the bottom (needs the new cellwater.osk).
- Rooms no longer sound like a tin can; the echo follows the room.
- People stay on the floor instead of stepping onto furniture, and stroll inside rooms without leaving them.
- Small shrubs stay visible until the player is right in front of them.
- Clouds and sky no longer shake while the camera moves (most visible at Helgen during the dragon attack and after loading a save there).
- Water keeps its waves: the wave texture is no longer shrunk when texture memory runs full, and shallow water is less transparent.
- Rivers no longer lose their waves when a save in a cave or house was loaded before one outdoors.
- New "Shadows" switch in Settings > Display (off by default): shadows of people and animals in sunlight, about 4 fps slower in Riverwood.
- All four shoulder buttons are used: L2 and R2 are the left and right hand, L1 sprints, R1 shouts (hold it for more words). In menus L1 and L2, and R1 and R2, still do the same.
- Not included yet: shadows of buildings and trees, shiny surfaces, the local map picture.
