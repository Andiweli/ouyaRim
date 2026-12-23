# Riding

How a horse is ridden, and where each number is from. "Seen" means measured in the original game with a scripted run
(walking a known time, reading positions from the console), "record" means Skyrim.esm.

| Part | File |
|---|---|
| the horse that is moved: speed, turning, jumping, stamina, water, saves | `engine/game/mount.c`, `mount.h` |
| which clip horse and rider play: one state machine for both | `engine/game/ride.c` |
| the horse drawn with those clips, its saddle bone | `engine/actor/actor_ride.inc.h` |
| the rider in the saddle, blows and the bow from it | `engine/game/body_ride.inc.h`, `player_body.c` |
| getting on and off, the view, theft, falls, being thrown off | `engine/app/app_mount.inc.h` |
| the clips (`horses.osk`) | `tools/oskc/lists/horses.txt`, `horses_fight.txt` |
| tests | `tests/game_mount.c`, scenario 16 (`tests/ingame_horses.cpp`) |

## Moving

The horse is a player body of its own (`OskPlayer`) with a horse's radius, step and slope, so walls, doors, stairs and
water are those everybody has. It is longer than wide: `nose_and_tail` keeps its head and hind quarters out of walls.

| | | from |
|---|---|---|
| walk, run, back | 125, 450, 108 units/s | record MOVT Horse_Default |
| sprint, swim | 600, 210 | records Horse_Sprint, Horse_Swim |
| speeding up, slowing down | 800 units/s² | seen |
| turning | 135 degrees/s, at once; it stops as the key is let go | seen (the record's number is twice that) |
| sprint | 7 stamina a second and 2 % of that for each unit of armour weight of the rider | `fSprintStaminaDrainMult`, as for people |
| stamina, health | its NPC_ record at its level | record |
| standing, the jump button | it rears; it jumps on the run only | behaviour graph |
| falls | the horse is hurt by the formula for people who are not the player, the rider is not | record, seen |

The stick is relative to the view. The view stays behind the rider and is dragged along when the horse turns by more than
90 degrees; 450 units back, 300 back and 90 higher with a weapon out (`fOverShoulderHorse...`,
`fOverShoulderRangedMounted...`). There is no first person on a horse in this version of the game; who came in the first
person has it again on foot. The HUD shows no stamina of the horse (seen: not even with none left).

## Fighting

- One-handed and two-handed blows go right or left, to the side the player looks to; the reach is at least
  `fMountedAttackRange` 135. Bows shoot a half circle ahead. No guard, no bash, no power attack, no spells.
- Enemies go for the rider. The horse under him is in nobody's fight (seen: three wolves around it, no harm to it).
- Off his back it is in the fight like anybody: a horse is Cautious (AIDT confidence 1), it kicks at one wolf and runs from
  three (seen). `cb_flees` has that for every animal: Cowardly ones always run, Cautious ones from more levels than their own.
- Animals with an aggro radius (wolves, bears) go for anybody who comes near and is no friend, not only for the player:
  `osk_quest_actors_near`.
- When the horse dies the rider goes down with it for 0.7 s, falls, lies a moment and gets up
  (`osk_pcombat_knock_down`).

## Theft

Getting on somebody's horse is a crime (horse theft) where it is seen, and counts in "Horses Stolen".
