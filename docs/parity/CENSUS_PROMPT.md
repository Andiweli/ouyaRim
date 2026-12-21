# Parity census: session prompt

Start Claude Code in the repo and give it this file:

    cd ~/OpenSK-Vita && claude "Read docs/parity/CENSUS_PROMPT.md and carry it out."

---

## Why this session exists

Every "full audit" so far found new bugs and some fixes broke other things, because parity was never
written down as a finite list, so no audit had a finish line and nothing caught regressions. Facts found
on 2026-12-20:

- The parity tests (tests/test_*_parity.c, about 7,400 lines) check TESV.exe's lists (674 natives,
  395 condition functions, the actor value table) mostly for EXISTENCE, not for matching behaviour.
- Since 2026-12-12: 185 commits, 34 of them fixes, several repairing an earlier commit
  (issue #18 was caused by db45fbd4).
- test_actor_data crashes now and then in three different places (HANDOFF, 2026-12-17/19/20); four ASan
  runs found nothing. Memory being overwritten somewhere can make any fix look like it broke something
  unrelated.
- Work is tracked issue by issue in HANDOFF.md and TASK_GRAPH.md; nothing records what is left.

This session produces that list and a number. It measures; it does not fix.

## Rules

Read AGENT_CONFIG.md, ARCHITECTURE.md, INTERFACES.md and the end of HANDOFF.md first.

Do not change anything under engine/, tools/ or shared/. New files go only under docs/parity/
(and test files in step 1 if needed). A bug you find becomes a ledger row; keep going. The one fix
allowed is the memory corruption in step 1, and only with a test that reproduces it.

Reference: the Ghidra project ~/OpenSK-Vita-cleanroom/work/TESV_research (program TESV.exe.unpacked.exe).
Query it headless only, always with -readOnly so parallel agents don't collide on the project lock:

    analyzeHeadless ~/OpenSK-Vita-cleanroom/work TESV_research -process TESV.exe.unpacked.exe -readOnly -noanalysis \
      -scriptPath ~/OpenSK-Vita-cleanroom/work -postScript DirectResearch.java <targets_file> <output_file>

Check DirectResearch.java's arguments before the first run (taken from application.log, not confirmed).
Reuse the existing scripts (DirectResearch, TargetResearch, RegionResearch, ExportResearch) and add new
ones in the same folder if needed. Raw decompiler output goes only to
~/OpenSK-Vita-cleanroom/work/*_private.txt, never into the repo. The ledger cites a function name or
address and describes the behaviour in your own words.

## Step 1: a baseline you can trust

- Run `ctest --preset host` 5 times. Record each test as pass, fail or flaky in docs/parity/BASELINE.md.
- Hunt the test_actor_data corruption: ASan+UBSan builds, macOS guard malloc (MallocGuardEdges,
  MallocScribble), the test in a loop under each. Find it or narrow it; write what you found.

## Step 2: count what the reference has (the denominator)

Count from the decompiled exe and the vanilla data, never from OpenSK-Vita's code. One CSV per area in
docs/parity/:

papyrus_natives, condition_functions, story_events, console_commands, actor_values, perk_entry_points,
magic_effect_archetypes, package_procedures, record_types_and_subrecords, gmsts_read_by_code, menus,
combat_and_ai_formulas (damage, XP, barter, detection, crime, leveling, bribe/intimidate etc.)

Columns: id, name, reference location (decomp function/address), osk location (file:function or empty),
status, evidence, notes.

Status, strictly:

| status | meaning |
|---|---|
| missing | no code |
| stub | returns a default or fakes it |
| partial | some cases handled; say which are not in notes |
| implemented | code exists, but no test compares it to the reference |
| verified | a test compares output to the reference's value for real inputs (name the test) |

"It looks right" is never verified. Existence checks (like the 674/395 list tests) count as implemented.

## Step 3: link existing evidence

- Map every check in tests/*parity*, quest_test, quest_helgen_test, script_vm_test, combat_test,
  magic_test etc. to the ledger rows it really proves. A row moves to verified only if the test checks
  behaviour against a reference value.
- Bring in the quest census (310 quests, HANDOFF issue #18 notes) as a content level metric: quests whose
  stages all complete, by questline.

## Step 4: where things break

Go through `git log` since 2026-12-07. List every commit that fixes something an earlier commit broke
(messages saying "since <hash>", "again", "no more", "restore", or a fix touching code changed less than
7 days before). Group by subsystem in docs/parity/REGRESSIONS.md. These coupled areas need tests before
anyone touches them again.

## Step 5: summary

docs/parity/SUMMARY.md:

- a table per area: total, missing, stub, partial, implemented, verified, % verified
- % verified (lower bound on parity) and % implemented or better (upper bound); true parity is between
- the 20 gaps that most block the main quest from MQ101 through MQ305, ranked
- rows that can't be tested yet, and what would be needed (e.g. an SKSE logger capturing input/output
  pairs from the real game)

## Delegation and finish

Up to 2 read-only agents (ECONOMY), split by area; each writes only its own CSVs. The lead merges them and
writes SUMMARY.md.

Done when every CSV row has a status and evidence, BASELINE.md lists every test, and SUMMARY.md gives the
numbers. Then stop and report. Do not start fixing.

## After the census (later sessions, not this one)

Fix loop: one group of ledger rows at a time; a failing test first; before merging, the full ctest and the
quest census; no merge if any previously passing test fails; flaky tests block; update the row.

Out of scope here: behaviour that only appears when the game runs (dragon flight, patrols, physics feel).
That needs a later phase comparing traces from real Skyrim (an SKSE logger on the same save and route)
with OpenSK-Vita's traces through trace_diff.py.
