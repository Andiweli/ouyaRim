# Review instructions

Failure here means one of these, and they are always Important:

- a save, a quest or the player's progress is lost or stuck
- the game crashes, runs out of memory or drops below 60 fps on a real Vita
- the installer or a converter damages the player's Skyrim folder or memory card
- game files, Sony SDK files or personal details end up in the repository

Rules for findings:

- A claim about behaviour names a file and a line. A claim about speed needs a HARDWARE measurement.
- If a bug is one of a kind that occurs elsewhere, name the other places.
- When a pak's layout or contents change, check that `STAGE_FORMAT` in `scripts/convert_all.py` went up, that the loader
  refuses or still reads the old version, and that the Windows build writes the same.
- When a save's layout changes, check that older saves still load.
- Smaller draw distances than Skyrim's are intended (see CLAUDE.md).
- Skip `third_party/`, `bench/hardware/` and anything the tests already check.
- Style and naming are nits: five at most.
