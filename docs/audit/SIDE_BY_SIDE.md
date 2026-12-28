# Side by side with the original game

Two checks to run before a release. They find small faults that no test asks about: a pose that freezes, a weapon that is not put
away, clothes that stay on a body. Both need the original game installed on this computer (it runs without a window and without
sound, `~/.opensk/original`). What they write lands below `build/` and shows the game's own work: never commit or publish it.

## Behaviour: `scripts/side_by_side.py`

```sh
cmake --build --preset host
python3 scripts/side_by_side.py --data ~/OpenSK-Vita-data-v24            # every scene, about a minute
python3 scripts/side_by_side.py --data ... --scenes people,crime         # some of them
python3 scripts/side_by_side.py --data ... --compare --all               # no playing; also what is known
```

Our game starts from `build/side_by_side/start.sav` (any save of ours after the opening; `--save` names another).

Exit 0: nothing new. Exit 1: `build/side_by_side/differences.txt` has a line for each difference that is not in
`scripts/side_by_side/known.txt`: scene, step, who, what, the original's values and ours.

The scenes are a table in `scripts/side_by_side/scenes.py`. Each becomes one Papyrus script; the original and our simulator run
that same script, which makes the actors, tells them what to do, and writes down for each of them where they are, health, combat,
weapon out, sneaking, what they hold, dead or down, animation events, and what a script gets when it asks. Ours also reports
poses that stand still, missing meshes and scripts that fail.

| Scene | What happens in it |
|---|---|
| races1, races2 | 35 creatures and fighters: calm, in a fight, hit, staggered, killed |
| people | a follower sneaks, draws, sheathes, waits, follows, is given things and gives them back; ten timid ones are struck |
| spells, bursts | 21 spells and shouts on somebody each; how far a burst reaches |
| things | door, lock, chest, trap; three bodies robbed; the dead raised; twelve seats, beds and workbenches |
| values | every actor value, potions and food, worn enchantments, powers and diseases, healing over time |
| crime, murder | theft, assault, trespass, fines; what each blow and a killing cost |
| summons, expiry | six summons: come, fight, sent away; what is left when the time is up |
| odd | an essential one goes down and gets up; sleep; a dragon flies, fights, dies |
| gifts | five people who follow nobody are given armour and a sword, stripped, given again; one becomes a follower and is sent home |

- The original's log is kept while its scene stays the same. After a change to a scene it is played again by itself (75 to 170 s a
  scene, one at a time); `--again original` forces it.
- Fights differ from run to run. A scene with something new is therefore played twice, and only what shows up both times is told.
- A difference is either ours to fix, or belongs in `known.txt` with its reason above it. Keep the patterns narrow. `LEFT` marks
  real differences that were left.
- What was fixed because of it is held by the in-game scenario 33 (`tests/ingame_alike.cpp`).

Not covered: pickpocketing and yielding (a script cannot ask for them), levers, the map's fast travel.

## Looks: `scripts/line_up.py`

The same creatures and spells before the camera of both games, at one place, hour, weather and distance, in pairs on a sheet.

```sh
python3 scripts/line_up.py list                    # the parts: who is in them, how long
python3 scripts/line_up.py original casters        # the original's pictures, about 5 minutes a part
python3 scripts/line_up.py vita                    # build/line_up/PART.txt, at most 3 minutes each on the Vita
scripts/vita_usb.py run --eboot --file autostart.txt=1 --file script.txt="$(cat build/line_up/casters.txt)" --timeout 6 --tag casters
python3 scripts/line_up.py sheet casters RUN       # RUN: that run's folder in bench/hardware
```

Everybody stands 400 units north of the camera (small ones nearer, big ones farther), and the next one comes 500 units further
east. The original puts a new creature up to 200 units beside the spot and turned any way, ours puts it on the spot facing the
camera: that difference means nothing. One original at a time: both tools wait while one is running.

Only pictures from a real Vita count. The simulator can tell whether a part runs through (`OSK_SIM_SCRIPT=build/line_up/PART.txt`
with `--still`), but it draws nothing.

What to look for:

- every creature: there at all, whole, upright, on the ground; no T-pose, in any of the three pictures of its attack
- wispmother: she has a body, not only her veil (she was invisible until actors format 11)
- casters: the hands glow before the spell leaves them, and the spell can be seen on its way
- `dead`: it lies limp on the ground, does not stand or float; ice wraith, atronachs and wispmother go their own way
- summons: the portal when they come, whole after 3 s, gone or dissolving at `goes`
- ghosts: a faint body with a bright bluish rim
- things: ash piles (they do glare)
- raised: up on its feet with the blue glow, then a pile of ashes and no body
- lydia: a follower here: in Daedric armour with the greatsword once it is given, in her own again afterwards; nazeem lies bare when robbed
- spells: in the hand, in flight, on the ground or the target; streams reach forward from the hand
