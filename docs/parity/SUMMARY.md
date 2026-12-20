# OpenSK-Vita Skyrim LE Parity Summary (Post-W1..W4 Fix Round + Systemic Audit Expansion)

## 1. Executive Totals

- **Original 12 Skyrim LE Reference Ledgers (`5,211` rows):**
  - **Verified (behavioral / omission-verified test assertions):** `434` (`8.3%`) → **`2,183` (`41.9%`)** (**+1,749 rows**, **5.0×**)
  - **Implemented + Verified:** `1,945` (`37.3%`) → **`2,509` (`48.1%`)** (**+564 rows**)
  - **Partial / Stub / Missing:** `153` partial, `201` stub, `2,348` missing (down from `2,763` missing)
  - **Three ledgers reached 100% verified:** Magic Effect Archetypes (`47/47`), Story Manager Events (`31/31`), and Combat & AI Formulas (`56/56`).
- **Expanded 14-Ledger Total (`5,328` rows, adding Ledgers 13 & 14 to close the runtime interaction blind spot exposed by issue #28):**
  - `2,219` verified (`41.6%`), `338` implemented (`2,557` / `48.0%` impl+), `208` partial, `203` stub, `2,360` missing.

## 2. Per-Ledger Breakdown (Original 12 Ledgers: Pre-Fix Round 4 → Post-W1..W4)

| Area | Rows | Missing | Stub | Partial | Impl | Verified | Verified (Before → After) | Impl+ (Before → After) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| [Record Types & Subrecords](record_types_and_subrecords.csv) | 1385 | 250 | 0 | 0 | 112 | 1023 | 69 → **1023** | 783 → **1135** (81.9%) |
| [Game Settings (GMST)](gmsts_read_by_code.csv) | 1983 | 1806 | 0 | 0 | 50 | 127 | 58 → **127** | 131 → **177** (8.9%) |
| [Papyrus Natives](papyrus_natives.csv) | 674 | 0 | 93 | 19 | 102 | 460 | 84 → **460** | 509 → **562** (83.4%) |
| [Condition Functions](condition_functions.csv) | 395 | 0 | 108 | 1 | 5 | 281 | 50 → **281** | 251 → **286** (72.4%) |
| [Magic Effect Archetypes](magic_effect_archetypes.csv) | 47 | 0 | 0 | 0 | 0 | 47 | 30 → **47** | 46 → **47** (100.0%) |
| [Perk Entry Points](perk_entry_points.csv) | 92 | 0 | 0 | 65 | 0 | 27 | 0 → **27** | 2 → **27** (29.3%) |
| [Story Manager Events](story_events.csv) | 31 | 0 | 0 | 0 | 0 | 31 | 20 → **31** | 20 → **31** (100.0%) |
| [AI Package Procedures](package_procedures.csv) | 33 | 1 | 0 | 5 | 8 | 19 | 12 → **19** | 27 → **27** (81.8%) |
| [Menus & SWFs](menus.csv) | 37 | 9 | 0 | 2 | 1 | 25 | 12 → **25** | 25 → **26** (70.3%) |
| [Combat & AI Formulas](combat_and_ai_formulas.csv) | 56 | 0 | 0 | 0 | 0 | 56 | 42 → **56** | 46 → **56** (100.0%) |
| [Console Commands](console_commands.csv) | 314 | 282 | 0 | 8 | 0 | 24 | 0 → **24** | 0 → **24** (7.6%) |
| [Actor Values](actor_values.csv) | 164 | 0 | 0 | 53 | 48 | 63 | 57 → **63** | 105 → **111** (67.7%) |
| **Total (12 ledgers)** | **5211** | **2348** | **201** | **153** | **326** | **2183** | **434 → 2183 (41.9%)** | **1945 → 2509 (48.1%)** |

## 3. Systemic Runtime Audit Expansion (Ledgers 13 & 14 — Closing the Issue #28 Blind Spot)

Testing the original 12 static `TESV.exe` table ledgers against [issue #28](https://github.com/j-w-i/OpenSK-Vita/issues/28) (Bleak Falls Barrow lever & rotating glyph pillars unresponsive to live player input) exposed a real audit blind spot: static table ledgers + direct-API quest replay (`osk_quest_activate()`) can pass while **live player-input → crosshair picking → NIF prop animation → inbound Papyrus event** pipelines are still incomplete.

Two new authoritative ledgers close this blind spot systematically (without special-casing any FormID):

| Systemic Runtime Ledger | Rows | Missing | Stub | Partial | Impl | Verified | Verified % | Impl+ % |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| [Inbound Papyrus Events (10,015 vanilla .pex)](papyrus_events.csv) | 93 | 9 | 0 | 46 | 4 | 34 | 36.6% | 40.9% |
| [World & Dungeon Interaction Pipelines (Live App)](world_interaction_pipelines.csv) | 24 | 3 | 2 | 9 | 8 | 2 | 8.3% | 41.7% |

Key systemic gaps now tracked explicitly for Phase 3:
1. **`WIP12`/`WIP13` (NIF `NiControllerManager` Prop Animations & `OnAnimationEvent`):** `PlayAnimationAndWait` currently resolves synthetically without advancing NIF prop transforms or firing completion callbacks from animated statics/activators (`49` vanilla `.pex` scripts rely on `OnAnimationEvent`).
2. **`WIP04`/`WIP07`/`WIP08` (Live Crosshair Picking & `XAPD` Activate Parents):** Non-door/non-container scripted `ACTI` picking, `TACT`/`MSTT` picking, and `REFR.XAPD` Parent-Activate-Only enforcement (`521` vanilla `.pex` scripts rely on `OnActivate`).
3. **`WIP14`/`WIP16`/`WIP17`/`WIP18` (Dynamic Collision, Non-Quest Triggers, World `OnHit` & Traps):** Updating Havok collision on animated gates/bridges, indexing non-quest dungeon `TRIG` boxes (`452` vanilla `.pex` scripts rely on `OnTriggerEnter`), dispatching `OnHit`/`DSTR` on world activators (`149` scripts), and live dungeon trap loops (`OnTrapHit`, `PLCD`).

## 4. Main Quest Campaign & 310-Quest Census (Post-W3 + LCTN Merge + Replay Bot)

### Canonical 18-Quest Main Quest Chain (`MQ101` → `MQ305`, `--walk-speakers`, cap 16M frames)
- **Result: 18 / 18 Main Quests COMPLETED** (ended at frame `6,214,149`, avg `12.0 µs`/frame, p99 `31 µs`).
- **15 / 18 quests completed with ZERO forced stages:** `MQ101`, `MQ102`, `MQ103`, `MQ104`, `MQ105`, `MQ106`, `MQ201` (previously never started!), `MQ202`, `MQ203`, `MQ204`, `MQ205`, `MQ206`, `MQ302`, `MQ304`, `MQ305`.
- **Total forced stages across the entire Main Quest:** **9** (`MQ102A`: 3, `MQ301`: 5, `MQ303`: 1).

### 310-Quest Cold-Start Census (`MQ,MS,DA,Favor,Freeform,CR,BQ,MGR,TGR,DBSideContract`, cap 150k frames)
- **Started:** `258` → **`259`** / 310
- **Completed:** `110` → **`113`** (`38` completed with 0 forced, up from `36`; `75` completed with forcing)
- **Stage progression:** `494` natural (+4), `388` dialogue (+15), `352` forced (-3)
- **Unbound natives hit in every run:** **none**

## 5. Automated Testing, Physical PS Vita Hardware & Real PC Skyrim LE Verification

- **Efficient Host Test Suite (`scripts/test_suite.py` + `CMakePresets.json`):**
  - `ctest --preset host-fast` (`-j8`, excluding 2 slow real-data IO tests): **114 / 114 PASS in 2.7s** (17× faster than the previous 44s sequential run).
  - `ctest --preset host` (full): **116 / 116 PASS in 46.5s**.
  - `host-asan` (ASan + UBSan across `test_actor_shutdown`, `test_actor_data`, combat, magic, and all 5 parity suites): **9 / 9 PASS in 4.8s** (0 sanitizer errors).
  - `test_oskc_subrecord_parity`: **1,078 `(REC, SUB)` pairs, 3,462 omission-verified checks in 57 ms**.
- **Host Visual Suite (`scripts/visual_test.py --mode host`):**
  - 8 canonical 960×544 real-Skyrim viewpoints (`riverwood_noon/dusk/night/bridge/fog`, `whiterun_approach`, `valley_forest`, `mountain_snow`) rendered in parallel in **0.8s**; **8 / 8 PASS**, TOD ordering invariant verified (`noon 94.1 > dusk 47.1 > night 15.3`), PSNR `99.0 dB` vs baseline, `0.00%` magenta.
- **Physical PS Vita Hardware Verification (`USB 054c:069b`, `--visual-vita --vita-menus --tag post_parity_hw`):**
  - Built ARM `eboot.bin` / `OpenSKVita.vpk` cleanly with all Step 1 + W1–W4 fixes and ran live on plugged-in physical Vita hardware.
  - **0 crashes, 0 alloc failures, 0 sync IO** across 4 visual routes, 2 matched `capture.txt` viewpoints, and automated `autostart.txt=1` + `menu_script.txt` UI tour:
    - `vis_inn_interior`: **37.5 FPS** (`26.7 ms` avg, `217` draws)
    - `vis_riverwood_day`: **29.3 FPS** (`34.2 ms` avg, `452` draws)
    - `vis_riverwood_dusk`: **27.7 FPS** (`36.2 ms` avg, `357` draws)
    - `vis_whiterun_city`: **29.7 FPS** (`33.7 ms` avg, `387` draws)
    - `match_riverwood_coc` Vita vs `osk-view`: **PSNR 16.37 dB**
- **Real PC Skyrim LE 3-Way Verification (`--skyrim-match`, `FNV_HEADLESS=1`, `0` sound):**
  - Runs retail `Skyrim.app` **100% headlessly and muted** (`bEnableAudio=0`, `fAudioMasterVolume=0.0000`) in **15.2s** at the exact `Skyrim.esm` `Riverwood` `COCMarkerHeading` `(17224.8, -47204.5, 64.1, yaw 58.7°, h=8.0)`.
  - 3-way pixel-aligned comparison (`Real PC Skyrim LE` vs `Host osk-view` vs `Physical PS Vita`): Real Skyrim LE vs Physical Vita **PSNR 14.10 dB**; Real Skyrim LE vs `osk-view` **PSNR 12.90 dB**.
