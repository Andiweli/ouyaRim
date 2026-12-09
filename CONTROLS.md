# Vita controls

The game renders at 960x544. Menu bindings:

| Input | Action |
|---|---|
| START in game | Pause / original system tab |
| SELECT tap (release before 0.35 s) | Four-way tween menu |
| Tween D-pad up / left / right / down | Select Skills / Magic / Items / Map |
| Tween CROSS | Open selected screen |
| Tween CIRCLE / SELECT / START | Resume |
| SELECT held for 0.35 s | Open inventory directly |
| SELECT + SQUARE | Open the existing magic menu directly |
| SELECT + L | Toggle free camera (press the combo before the inventory hold fires) |
| SELECT + START | Toggle debug HUD |
| L + START / R + START | Quick save / quick load |
| System/save/load/settings D-pad | Navigate; left/right changes settings |
| CROSS / CIRCLE | Select / back (save overwrite needs a second CROSS) |
| START in an in-game UI | Resume |

Inventory and map opened from the tween return there with CIRCLE. Magic retains its existing live-world
behaviour and returns to the game with CIRCLE, START or SELECT. Skills shows all 18 skills as a static level-15
list with empty progress tracks until a public player-skill/XP backend exists; it does not award skills or perks.
The existing map keeps D-pad pan, L/R zoom, SQUARE centre and TRIANGLE show-undiscovered controls.

Free camera keeps L/R down/up and CROSS fast while SELECT is released. Normal game movement and combat:
left stick move, right stick look, CROSS activate, TRIANGLE jump, CIRCLE held sprint, SQUARE draw/sheathe
(hold: shout); L/R block/attack or cast the equipped hand's spell. D-pad left toggles first/third person,
up/right zoom third person, down sneaks. See docs/combat/README.md, docs/magic/README.md and
docs/inventory/README.md for details.
