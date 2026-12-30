# OpenSK-Vita

What the code doesn't show. How a part works is in `docs/`; past decisions and measurements are in `HANDOFF.md`, a long
log with the newest entries at the end, so search it instead of reading it through.

## Checks

- `cmake --preset host && cmake --build --preset host`, then `ctest --test-dir build/host -L fast -j6 --timeout 900`.
  A few long-session tests time out when the machine is loaded, so rerun a failure alone before believing it.
- `scripts/ci.sh` is the full check: the no-OpenGL guard, host build and tests, and the Vita build.
- Before a release, the tour of 26 places on the real Vita against 1.2.0's numbers: `scripts/tour.py` (its help says how).
- To see a change in the running game, follow `.claude/skills/verify/SKILL.md`.

## What counts as proof

- Speed and pictures count only from a real Vita. The computer build and Vita3K show whether the logic is right; Vita3K
  draws some things wrong by itself, so a visual fault there is not a bug until the Vita shows it too.
- The original game's data and behaviour are the reference. When something differs, fix every place with the same cause,
  not only the one that was reported.
- Converted data goes stale: when a converter's output changes, raise its `STAGE_FORMAT` in `scripts/convert_all.py`, and
  rebuild the data folder before looking for a bug in what it holds.

## Settled choices

- Rendering stays at 960x544. The scene is limited by vertices, so a lower resolution costs sharpness and gains little;
  look for speed in triangles, draws, shaders, CPU work and streaming.
- The 3x3-cell detail area, 864-unit grass and 2350-unit shadows are smaller than Skyrim's on purpose: that is what 60 fps
  allows.
- SceGxm only, no OpenGL layer (`scripts/check_no_gl.sh` enforces it).

## The real Vita

- Use it over USB with `scripts/vita_usb.py`, which queues runs from all checkouts on one lock. Leave the card and the
  network alone while the game runs: uploads during a run came just before crashes and a damaged file system.
- Never send vitacompanion `destroy` or `reboot`. `destroy` powered the Vita off, and it can't be switched on remotely.
- Before unattended work run `scripts/vita_usb.py awake HOURS`, because a Vita in standby can't be woken over the cable.
- Copy a file off the card before replacing it, unless the computer can build the same one again.

## Working next to others

- Start Vita3K with `scripts/vita3k_run.sh`, which mutes it. People take calls next to these runs.
- Vita3K's data folder is shared by all checkouts, so remove only the trigger files you put there.
- Git's stash is shared by all worktrees too. Set work aside with a commit on your own branch.
- The repository is public: no game files, Sony SDK files or personal details in commits, logs or pictures.
