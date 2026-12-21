---
name: verify
description: See a change work in the running game, on the computer first and then on a real PS Vita. Use before calling an engine, converter or shader change done.
---

# Verify a change

Pick the cheapest level that can prove the change wrong, then the real Vita if it touches what the player sees, feels or
how fast it runs. Say which level each claim rests on.

The levels below need converted game data (`~/OpenSK-Vita-data-v10` here; `scripts/convert_all.py --out DIR` makes it).
Without it, as in a cloud session, run the fast tests, and report that the game itself was not run.

## 1. The computer: logic, quests, movement

`build/host/engine/app/osk-sim` is the whole game without a picture; its options are at the top of
`engine/app/host/main_host.c`.

```sh
cmake --build --preset host --target osk-sim
build/host/engine/app/osk-sim --data ~/OpenSK-Vita-data-v10/ --load SAVE --frames 9000 > out.log 2>&1
```

`OSK_BOT=mq` plays the main quest by itself from the save, `OSK_MQ_SAVES=DIR` keeps a save per quest and per place it got
stuck. `grep -E "FORCED|STUCK|FELL"` shows what went wrong: a forced stage is a failure, not progress. Run from the same
save with and without the change, several times each, because fights and wandering people differ from run to run.

## 2. Vita3K: menus, scripts, crashes

```sh
cmake --build --preset vita
scripts/vita3k_run.sh --vpk build/vita/engine/app/OpenSKVita.vpk --seconds 90 --window-shot 60
```

Pictures and speed from here prove nothing about the Vita.

## 3. The real Vita: pictures and speed

Commit first, since a build id ending in `+` is refused.

```sh
cmake --build --preset vita
scripts/vita_usb.py status
scripts/vita_usb.py run --eboot --file intro.txt=60 --timeout 30 --tag NAME
```

It waits for its turn, closes the game at the end, and puts logs and numbers in `bench/hardware/` and pictures in
`~/OpenSK-Vita-shots/`. The trigger files `--file` can set are in `docs/VITA_AUTOMATION.md`. For speed, run the same route
on the old and the new build and compare p50, p95 and the slow frames. For a visual fix, look at a picture of the same
place before and after.

## Report

What was run, what it showed, and what was not checked. Something that should fail (a locked door, no gold, a full
container) belongs in it as much as the normal case.
