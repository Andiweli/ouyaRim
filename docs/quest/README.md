# Quest runtime (Agent Q1)

Skyrim quest logic runs on the real data: quests, stages, objectives, aliases, globals and the CENSUS priority‑1
natives are backed by records.osk tables. Stage fragments run on the Papyrus VM (engine/script).

```
Skyrim.esm + Update.esm ── osk-records ──► records.osk: QUST GLOB REFL LCTN (+ NPC_ FACT FDIR STRP from B3)
scripts.osk (S) ───────────────────────────────────────────────────────┐
engine/quest: quest state, aliases, globals, ref/value stores, 159 natives ──► osk_script_run_fragment / VM
engine/app: quest_step() = osk_quest_init at load, osk_quest_update(dt, player, 1500 us) per frame, HUD line
```

## Files
| Path | What |
|---|---|
| `shared/include/osk/records_quest.h` | **Proposed format**: QUST / GLOB / REFL / LCTN rows and list entry layouts |
| `tools/oskc/quest_records.{h,cpp}` | Converter (called from `rec::convert_records` through a small sink; 21 lines added there) |
| `tools/oskc/main_records.cpp` | Atomic write (temp file + rename). Keeps entries of the existing records.osk that it does not produce (`--no-keep-existing` turns that off) |
| `engine/quest/quest.h` | API: `osk_quest_sys_*` (instance over tables + VM) and the app singleton `osk_quest_init/update/hud_text/shutdown` |
| `engine/quest/quest.c` | Quest state, alias fill, globals, reference + key/value stores, VM hooks, save/load |
| `engine/quest/quest_natives.c` | Natives (bind table at the end of the file) |
| `engine/quest/quest_app.c` | Loads records/scripts paks, creates the VM (4 MB) and the system, demand-loads classes |
| `bench/script/` | `osk-quest-replay` (host) and `osk_script_bench.vpk` (title OSKQ00001): MQ101 replay + stage storm |
| `tests/quest_test.cpp` | Synthetic ESM + synthetic PEX through converter, VM, quest module, natives, save/load |

Module line (added in this branch): `osk_add_module(quest    DEPS osk_core osk_script osk_asset)`.

## Formats (records.osk, proposed)
- **QUST** (64 B rows, 1,815 quests): name, editor id, DNAM flags/priority/type, ENAM event, and lists: stages
  `{index, flags, log_first, log_count}`, logs `{stage, QSDT flags, CNAM text in STRL, NAM0}`, objectives
  `{index, flags, NNAM text, target_first, target_count}`, targets `{alias, flags}`, aliases (16 u32, see
  `OskRecQuestAlias`), QTGL globals. Totals: 5,227 stages, 5,302 log entries, 1,452 objectives, 12,894 aliases.
- **Alias fill** is classified by the converter and resolved where it can be done statically: 6,018 of 12,894.
  | fill | aliases | resolved offline |
  |---|---|---|
  | forced reference (ALFR) | 2,687 | 2,687 |
  | unique actor (ALUA → its single ACHR; LCUN fallback) | 2,903 | 2,880 |
  | location alias + location ref type (ALFA + ALRT → LCTN LCSR) | 2,036 | 228 (others resolve at runtime once the location alias is filled) |
  | external alias (ALEQ/ALEA) | 83 | 60 |
  | specific location (ALFL) | 162 | 162 |
  | created reference (ALCO) | 629 | 0 (runtime: placeholder ref created at the "create at" alias) |
  | from story event (ALFE) | 294 | 0 |
  | location of a ref alias | 48 | 1 |
  | conditions / find matching | 4,052 | 0 (needs the condition evaluator, not done) |
  The 72 "unresolved" ALFR targets in records_report.txt are all `0x14` (PlayerRef, which is not an ESM record).
- **GLOB** (8 B, 667): FLTV value, FNAM type, constant flag (record flag 0x40).
- **REFL** (64 B, 55,828): script-relevant references (persistent REFR, all ACHR, REFR with VMAD, alias/location
  refs): base, interior cell or world, position/rotation (radians), scale, flags (persistent, initially disabled,
  actor), enable parent (XESP), persistent location (XLCN, falling back to the interior cell's XLCN), linked refs (XLKR).
- **LCTN** (40 B, 638): name, parent, world marker, keywords, location-ref-type refs (LCSR/ACSR), unique actors (LCUN/ACUN).
- Size: records.osk 6.6 → 12.4 MB (REFL 4.0 MB, STRL +0.13 MB journal text, QUST 1.2 MB). The runtime loads
  QUST GLOB REFL LCTN FDIR NPC_ FACT STRP (10.9 MB), not STRL.

## Runtime semantics (v1)
- **Start** (`Quest.Start`, `SetStage` on a stopped quest, start game): fill aliases (static resolution, then
  external / location-ref-type / location-of-alias / created refs at runtime), attach the quest's VMAD scripts
  (quest + alias scripts), queue `OnInit` for the quest and its alias instances, set the start-up stage.
  Run-once quests do not restart.
- **Start game**: every start-game-enabled quest without an ENAM story event (334 vanilla quests). MQ101 is *not*
  start-game enabled in the data (flags 0x100 run once). The new game starts it explicitly (`new_game_quest`).
  The engine-side new-game trigger is an assumption, not taken from data. Queued OnInit events are dispatched
  between quest starts so the VM's event queue cannot overflow.
- **SetStage**: unknown stage → false; done stage → false unless ALLOW_REPEATED_STAGES; marks done, current stage =
  last set, applies the first log entry's complete/fail flags (log conditions are not evaluated), runs the stage
  fragment, shut-down stage stops the quest.
- **Stop**: sets the shut-down stage if not done yet, clears alias fills. Script instances stay.
- **Objectives**: displayed/completed/failed bits; completing shows; HUD shows the most recently displayed open
  objective (falls back to the highest-priority running quest), `<Alias=Name>` tokens replaced by the filled
  NPC's or location's name.
- **References**: `RefState` hash (default 4096 slots): enable state (explicit or initial, enable parent with the
  opposite flag, 8 levels), moved position (MoveTo/SetPosition/SetAngle), activation blocked, lock, open,
  dead, deleted, dynamic refs (PlaceAtMe and created aliases: form ids 0xFF000000+). `Is3DLoaded` is true when
  the ref is enabled and within `detail_radius` cells of the player in the same world (or in the player's interior).
  Refs not in REFL (non-persistent) count as loaded.
- **Values**: one key/value hash (8192 slots) for actor values (by FNV hash of the name; defaults from NPC_ DNAM
  health/magicka/stamina + 50 and AIDT), faction ranks (override, else NPC_ SNAM), relationship ranks, faction
  reactions (override, else FACT XNAM), location keyword data, location cleared, inventory count deltas.
- **Scenes**: `instant_scenes` (default on). `Scene.Start` runs the scene's begin fragment, phase begin/end fragments
  in phase order and its end fragment at once (no dialogue or AI yet). `IsPlaying` is false.
- **Presentation**: Debug.Notification/MessageBox, Message.Show/ShowAsHelpMessage, FadeOutGame, Sound.Play,
  MusicType.Add/Remove, ImageSpaceModifier, Weather, ShakeCamera/Controller, title sequence, HUD cart mode,
  effect shaders, PlayAnimation/PlayIdle (return true at once): no-ops, logged once per kind, with an
  `OskQuestHooks` table (`message`, `fade`, `sound`, `music`, `imagespace`, `weather`, `camera_shake`,
  `player_moved`, `objective`, `stage`) for UI/audio/gfx.
- **VM hooks**: `form_is_a` (Actor = REFL actor flag / player / NPC_ base of dynamic refs; ObjectReference = REFL or
  dynamic; unknown forms pass), `attach_on_demand` (attaches the base object's + the reference's VMAD scripts once).
- **Save/load** (`osk_quest_save/load`, magic `OSQS` v1): touched quests by form id (flags, stage, stages done by
  index, objective states, alias fills by alias id), globals that changed, ref states, key/values, game time, then
  the VM blob (`osk_script_save`). Quest data is matched by form id/stage index, so a save survives re-conversion.
  The VM limitation applies: suspended script stacks are not restored.

## Measurements
All numbers are labelled. Vita3K runs show correctness only. Nothing here was measured on a real Vita.

**MQ101 Helgen replay** (`osk-quest-replay --verbose --save-check`): 60 Hz frames, 1.5 ms budget, 334
start-game quests running in the background, `Is3DLoaded` forced true. The quest's stage is forced to the next
defined stage after 240 frames without progress.
- Stages done 111/124, final stage 1000, quest completed. **The scripts set 5 stages themselves: 0 (start-up),
  10, 70, 250 and 1000 (set by stage 900's fragment).** The replay forced 106 stages. Helgen moves forward through scenes with
  dialogue, AI packages, combat, trigger volumes and the player, and none of these are simulated yet.
- MQ101 frames: 2,548 instructions, 787 native calls, 0 VM errors, 7 instant scenes, 4 objectives shown,
  save 277 KB, load ok.
- **HOST** per-frame cost: avg 0.3 µs, p99 1 µs, max 27 µs. The 1.5 ms budget was never reached. Peak 499
  instructions in one frame. 7.4 M instr/s over the frames that ran code. These runs are tiny, so per-call overhead
  dominates.
- **HOST** init: 334 start-game quests, 523 classes loaded, 794 instances: 2.4 ms with warm files (the app run
  showed 22 ms). VM heap 97 KB.
- **EMULATOR (Vita3K)**: the same VPK ran all three passes with results identical to the host run (111/124,
  5 by script, 0 errors, save/load ok; storm instruction and error counts identical). Timings are emulator time and
  are not quoted.

**Stage storm** (`--storm N`): every stage fragment of the first N quests with fragments, in ascending order,
unbudgeted, real natives.
- **HOST**: all 849 quests: 4,088 stages set, 555,290 instructions, 51,971 native calls, **27.9 M instr/s**, plus
  1,097 VM runtime errors. Most of these errors are None receivers from the 4,052 aliases filled by conditions,
  which this engine does not evaluate yet. 100 quests: 13.5–14.5 M instr/s.
- **Real Vita**: not measured. Run `osk_script_bench.vpk` on hardware (data in `ux0:data/opensk/script_bench/`).
  The `SCRIPT_BENCH` lines in `ux0:data/opensk/script_bench_log.txt` give the device figure.

Run in Vita3K:
```
scripts/vita3k_run.sh --vpk build/vita/bench/script/osk_script_bench.vpk \
  --data ~/OpenSK-Vita-data/records.osk:script_bench/records.osk --data ~/OpenSK-Vita-data/scripts.osk:script_bench/scripts.osk \
  --log script_bench_log.txt --done-marker SCRIPT_BENCH_DONE --seconds 300
```

## Q2: conditions, story manager, scenes, dialogue (2026-12-08)
Contract: `shared/include/osk/records_dialogue.h` (PROPOSED, records v1.4). New tables in records.osk:
'CNDP' (condition pool, 32 B OskRecCond), 'QCND' (per quest: dialogue/event conditions, condition aliases with a
fill hint, log and target condition blocks), 'DIAL', 'INFO' (responses, voice "plugin:stem", choices), 'SCEN'
(phases, actions), 'SMND' (story manager nodes), 'VTYP', and the 'STRD' string pool. Converter:
tools/oskc/dialogue_records.cpp (called from records_convert.cpp), with a census of CTDA functions in records_report.txt.

- **Conditions** (engine/quest/quest_cond.c): OR binds to the next condition, groups are AND-ed. Run-on subject,
  target, reference, alias, event data, quest alias. Globals as values. About 30 functions are simulated (GetIsID,
  GetStage(Done), GetInFaction, GetIsVoiceType, GetIsAliasRef, GetVMQuestVariable, GetGlobalValue, keyword and location
  functions, IsSceneActionComplete, GetEventData, ...). Functions with world state we don't simulate return 0. Unknown
  functions pass (`cond_unknown_pass`), except in strict mode, used for dialogue and scene line selection.
- **Condition aliases** are filled at quest start: event data first, then LCTN (locations) or REFL (refs) with a
  prefilter from the hint (base form, keyword, location, actor). Disabled, dead and already-used refs are skipped, and
  "closest" is honoured.
- **Story manager** (quest_story.c): `osk_quest_story_event()` walks SMEN, then its children in sibling order, checks
  node conditions, and starts quests whose QCND event conditions pass. `Keyword.SendStoryEvent(AndWait)` sends SCPT;
  dialogue sends ADIA. The app does not send CLOC/KILL yet (needs world location and combat).
- **Scenes** (quest_scene.c): timed phases. Dialogue actions pick an INFO and run its BEGIN/END fragments with
  akSpeakerRef. A line lasts as long as the `scene_line` hook says, else 0.5 s + 0.07 s/char. Phase completion
  conditions are checked, and a phase timeout (20 s default) is counted. Scenes flagged "begin on quest start" start
  automatically. `GetOwningQuest()` on scene and INFO fragments now returns the owning quest (it returned self before,
  which turned every fragment SetStage into a no-op).
- **Dialogue** (engine/dialogue/): `osk_dialogue_begin(ref)` sends ADIA and picks the best HELO greeting (quest
  priority, then DIAL priority), falling back to IDLE. `update()` takes D-pad/CROSS/CIRCLE input. Topic choices come
  from TCLT links, else from the top-level branch list. Voice is played positionally (OSK_SCAT_VOICE) from voices.osk
  as `sound/voice/<plugin>/<voicetype>/<stem>_<n>.fuz`. App: CROSS with no door target talks to the actor within
  200 units inside a 25° cone. main_vita.c draws the speaker, the wrapped line and the choice list, or a scene subtitle.
  Opt-in demo: ux0:data/opensk/dialogue_demo.txt holding an ACHR id in hex starts a talk at frame 600 and auto-advances.

Measurements (HOST, osk-quest-replay MQ101 on the real data):

| run | stages | natural (strict) | forced |
|---|---|---|---|
| Q1 baseline | 111/124 | 5 | 106 |
| Q2 default (timed scenes, 20 s phase timeout) | 89/124, completed | 27 (2) | 62 |
| Q2 `--instant-scenes` | 104/124 | 27 | 77 |

"Strict" counts stages reached before the first forced stage or scene phase timeout. Remaining MQ101 stages wait on
AI packages, trigger volumes and combat.

Other HOST numbers:
- osk-records total time: 0.4-0.8 s.
- Dialogue init: 0.45 ms. begin (greeting pick): 0.3-0.7 ms. Topic list: up to 0.4 ms.
- Condition alias fill: up to 2.8 ms per alias.

Demos (HOST): `osk-quest-replay --talk "Lucan Valerius"` starts MS13 at stage 10 ("Retrieve the Golden Claw")
through the INFO fragment. `--talk Alvor` shows the Riverwood greeting and forge topics, with voices found in
voices.osk.

EMULATOR: Vita3K ran the main VPK with the demo on Alvor (00013482). The lines render on screen and the run has no new
crash markers. Results are in build/vita3k_results/q2_dialogue (not committed). Voice playback was not checked there.

## Q3: quest <-> world integration (2026-12-08)
Branch t3/quest-dialogue-integration. New file engine/quest/quest_world.c; the APIs are listed in INTERFACES.md (Q3).

1. **Scene lines need a listener in range.** The `scene_line` hook (engine/dialogue) shows the subtitle and plays the
   voice only when the speaker is loaded (`actor_position` answers, in the app the actor pool) and is within
   `scene_hearing_radius` (1500 units) of the listener that the app sets each frame (`osk_dialogue_set_listener`: the
   player position, world, interior cell). Without `actor_position`, the quest ref position has to be in the same
   world/cell. The hook still returns the line duration, so scenes advance at the same pace everywhere. 1500 is our own
   choice: Skyrim.esm has no subtitle distance GMST (the nearest ones, fAIInDialogueModeWithPlayerDistance and
   fAISocialRadiusToTriggerConversation, are both 500).
2. **Quest load resets the VM and globals.** `osk_quest_load` clears scenes, sets every global back to its GLOB record
   value (saves hold only the changed ones), calls `osk_script_reset`, then restores. The app.c GLOB workaround
   (`save_reset_globals`) is gone. Running script threads are now saved as 'STK2' and restored (latent waits resume
   as timed waits, engine-latent calls complete with their default result), so a save made while a fragment waits no
   longer loses that thread. test_app_save asserts that the VM blob is identical after the round trip and that no
   thread was dropped.
   **Clock:** GameHour, GameDaysPassed, GameDay, GameMonth and GameYear (Skyrim.esm 0x35..0x3A) follow the env clock.
   Env day 0 maps to the GameDay/GameMonth/GameYear record date (17 Last Seed 4E 201); GameDaysPassed = env days. Once the game drives the
   clock, the quest system's own `game_days` stops advancing. A script write to GameHour or GameDaysPassed moves the
   env clock (`osk_env_set_time`).
3. **Objectives.** `osk_quest_objective_text` substitutes the filled alias names. `osk_quest_objective_targets` follows
   QSTA targets, runs their QCND target conditions and resolves each target: the game's live actor position first
   (world fns), then the moved or placed position, then REFL. A target outside the player's world or cell points at its
   location's MNAM marker (`approx = 1`). Disabled and deleted targets are skipped, dead ones are kept.
   `osk_quest_active_targets` lists the HUD quest first. The HUD compass shows the targets in the player's space
   (refreshed every 30 frames). The ui journal uses the quest module's QUST/STRP tables and objective text, which saves
   2,469,440 B resident (the QUST + STRP payload sizes in the live records.osk).
4. **Story events from the world.** The app checks the player's location every 10 frames, outside transitions. The
   location is the cell's OSKX XLCN, or the soundscape OSSC table for exterior cells without ext data. It is passed to
   `osk_quest_player_changed_location` (CLOC + `set_player_location`). Player combat kills call
   `osk_quest_actor_killed` (KILL story event). Script `Kill()` marks the actor dead and sends OnDeath, but sends no KILL
   event.
5. **Three-state enable.** `osk_quest_ref_enable_state` returns default, enabled or disabled. World: an explicit state
   wins over the initial flag and enable parents, and persistent refs that start disabled are parsed as renderable when
   a state source is installed (masked until enabled). Actors (A1's module, small hook): placements that start
   disabled spawn once a script enables them. Disabled or moved-away actors are released (checked every 15 frames).
   MoveTo inside the current location teleports the actor and resets its home and path.
6. **Traits.** GetIsVoiceType, GetIsRace and GetIsSex (and the dialogue speaker filters) use the traits NPC_ from the
   world fns (app: `osk_actors_traits_npc`; replay: ACHR -> NPCA from actor_records.osk). The fallback is the REFL base
   NPC_ plus its TPLT "use traits" chain.

Measurements (HOST, osk-quest-replay MQ101; records.osk from 12:12, not regenerated):

| run | stages | natural (strict) | forced | scenes / lines / phase timeouts |
|---|---|---|---|---|
| before (f5de356) default | 89/124, completed | 27 (2) | 62 | 14/14, 106, 35 |
| Q3 default | 89/124, completed | 27 (2) | 62 | 14/14, 106, 35 |
| before `--instant-scenes` | 104/124 | 27 (2) | 77 | (instant count not recorded) |
| Q3 `--instant-scenes` | 104/124, completed | 27 (2) | 77 | 0 timed; 7 instant |

The counts did not change, as expected:
- The replay neither moves a player nor kills anything, so no CLOC or KILL events fire.
- It sets no listener, so every scene line counts as heard (106 heard, 0 silent).
- The traits function does not change any MQ101 condition result: 23,300,499 conditions evaluated, 1,782,687 unknown,
  identical before and after.
- The save check is unchanged at 279,089 B. The replay saves with no live thread.

Talks are identical to the baseline apart from the new hearing line:
- Hod: voice type 00013ae6, greeting INFO 00016cf8 voiced from voices_generic, MS14 stage 1.
- Alvor: 11 lines, all voiced and clip-timed.

`--verbose` now prints marker targets. After MQ101: "CW00B obj 2: ref 0001b131 at (135075 38414 -12260) world 0001691d
(location marker)".

Real-data save round trip (HOST, `osk-sim --save-test` / ctest save_roundtrip_real):
- Before: KNOWN ISSUE, VM blob 210053 -> 209964 B after load, because one thread waiting in
  companionshousekeepingscript.setupcompanions was dropped.
- Q3: identical (210205 B, 737 instances, 1 thread restored, 0 dropped).

EMULATOR (Vita3K, correctness only; two 150 s autostart runs at the Riverwood spawn, results in the session scratchpad,
not committed):
- No new crash markers: the 3 boot `handle_access_violation` lines are the known ones.
- Runs reach frame 4201.
- `quest: player location 00000000 -> 00013163: CLOC event started 6 quests` (CRHoldExpansion, WIChangeLocation01-04/08).
- Scene lines from the Morthal/Riften/Ivarstead/MG01/MS08 scenes: 0 heard, 26 silent at 95 s. The scenes still finish.
- Quest clock: 0.521 days at 95 s, matching the env time (12.5 h).
- No compass quest marker: a new game has no displayed objective with a target.

Tests (HOST):
- quest_test: three-state enable, ref_moved, actor_killed, traits voice type, clock calendar and script writes, load
  resetting globals and the VM, objective text and targets (live, placed, other world, active).
- dialogue_test: hearing far / near / other world / interior / not loaded.
- script_vm_test: STK2 restore of a waiting thread and a budget-paused thread, identical re-save, osk_script_reset.
- world_enable_test (new): world enable masks with default / enabled / disabled answers.
- test_app_save: VM equality assertion.
- No actor-module test: the actor tests need the real paks. The actor hook is exercised only by the app.

## Known gaps
- Story events from the world: only CLOC (player location) and KILL (player combat kills) are sent. Script `Kill()`,
  NPC-vs-NPC deaths, trigger volumes and the other event types (SCPT and ADIA aside) are not. Packages and triggers are not
  simulated, so many stages still need forcing in the replay. The replay itself moves no player and kills nothing.
- (H3) Generic dialogue voices for the slice's actors are in voices_generic.osk (see docs/audio/AUDIO_PLAN.md section 8);
  line timing uses the clip length (osk_audio_clip_duration) with the text estimate as fallback.
- Dialogue does not freeze the player or turn the actor. (Q3: GetIsVoiceType/GetIsRace/GetIsSex use the traits NPC_.)
- Quest markers: no door graph, so targets in another cell point at their location's world marker, and interior targets
  without an exterior location marker are not shown. The compass shows only targets in the player's space. Markers on
  the local map are not drawn yet.
- Actor hook: quest state is polled every 15 frames. MoveTo into another location releases the actor; it reappears
  when the player gets there. Actor positions are not in the save beyond the quest's moved state.
- Inventory is a count store. AddItem does not create real items and RemoveAllItems is unbound (default handler).
- `MoveTo` on the player calls the `player_moved` hook, which the app does not wire yet. (Q3: world and actors read the
  quest enable state and moved positions.)
- Class payloads are read with synchronous pak reads when first used (at init, 523 classes for the start-game
  quests). Later first uses can cause a small hitch on Vita.
