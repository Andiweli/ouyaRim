# Task graph

Status legend: READY (can start), IFACE (needs agreed interface), DEP (needs another subsystem),
HW (needs real Vita), INTEG (ready for integration), OPT (ready for optimisation), DONE.

Converted data lives OUTSIDE the repo: `/Users/jwalr/OpenSK-Vita-data/` (paks, logs, captures).
Source data (read-only!): `~/Library/Application Support/Steam/steamapps/common/Skyrim/Data` (LE).

## File ownership (wave 1)
| Agent | Branch | Owns |
|---|---|---|
| A gfx | `wave1/a-gfx` | `engine/gfx/**`, `engine/shaders/CMakeLists.txt`, `engine/shaders/embed*`, `engine/shaders/bringup_*.cg`, `bench/gxm/**`, `tests/gfx*` |
| B1 assets | `wave1/b1-assets` | `tools/oskc/` files `bsa*`, `dds*`, `texture*`, `nif*`, `mesh*`, `main_bsa.cpp`, `main_mesh.cpp`, `main_tex.cpp`, `util*`; `third_party/meshoptimizer/**`; `tests/oskc_assets*` |
| B2 world conv | `wave1/b2-world` | `tools/oskc/` files `esm*`, `world*`, `terrain*`, `cell*`, `strings*`, `main_world.cpp`; `scripts/convert_*.sh`; `tests/oskc_world*` |
| C core/platform | `wave1/c-core` | `engine/core/**`, `engine/platform/**`, `bench/platform/**`, `tests/core*`, `tests/platform*` |
| D streaming/world | `wave1/d-world` | `engine/asset/**`, `engine/world/**`, `tests/asset*`, `tests/world*` |
| E visual/shaders | `wave1/e-visual` | `engine/shaders/*.cg` (not `bringup_*`), `engine/shaders/shader_abi.h`, `docs/visual/**` |
| F gameplay | `wave1/f-game` | `engine/game/**`, `tests/game*` |
| G research→test infra | `wave1/g-research` | `docs/audit/**`, `HARDWARE_CONSTRAINTS.md`, `scripts/vita3k*`, `scripts/ci.sh`, `bench/host/**`, `tests/infra*` |
| Lead | `main` | `shared/**`, `engine/common/**`, `engine/app/**`, root CMake/cmake/, top-level docs |

Each agent may add `tests/<prefix>*.cmake` files (auto-included) for its tests.

## Wave 1 tasks
| ID | Objective | Agent | Depends | Acceptance | Status |
|---|---|---|---|---|---|
| T-A1 | GXM bring-up: context, display queue (3 buffers), depth/stencil, shader patcher, GPU memory heaps, fenced deferred frees, clear+triangle on Vita3K | A | — | VPK runs in Vita3K, log shows frames | DONE (merged) |
| T-A2 | `OskGpuApi` implementation: mesh/texture/terrain create from in-place payloads; draw-list submission with state sorting; debug text | A | T-A1 | test pak renders | DONE (merged) |
| T-A3 | GXM microbenchmarks (draw throughput, submit cost, texture formats, alpha test, uniform upload, RT switch) | A | T-A1 | bench VPK + CSV | DONE (emulator CSV; HW pending) |
| T-B1 | BSA v104 reader (zlib), DDS→OSKT (UBC swizzled mips, class size caps), NIF static → OSKM (NiTriShape/Strips, BSLightingShaderProperty, alpha), meshoptimizer | B1 | — | converts all Whiterun/Riverwood meshes; validation report | DONE (merged; 6980 meshes, 5286 textures, 0 failures) |
| T-B2 | ESM/ESP reader (groups, compressed records, load order), Tamriel cells + REFR + LAND → OSKC/OSKL/OSKW, BTR/BTO LOD index | B2 | (mesh conversion via B1 for LOD) | world pak for Riverwood–Whiterun region; validation | DONE (merged; 168 cells, 9955 refs) |
| T-C1 | core: log, mem budgets, arena/frame/pool/handle/heap, jobs, profiler(+CSV), NEON math; platform: threads, files, input, vmem, clocks | C | — | host tests pass; Vita build links | DONE (merged) |
| T-C2 | Vita memory probe (max main/CDRAM/phycont allocatable per mode) | C | T-C1 | probe VPK; Vita3K numbers labelled | DONE (emulator; real HW pending) |
| T-D1 | Pak mount + IO thread streaming + residency manager over `OskGpuApi` (mock-tested) | D | T-C1 (stubs ok) | host tests w/ synthetic paks | DONE (merged) |
| T-D2 | World grid streaming, visibility (frustum, cell AABB, ref spheres), LOD, draw list building | D | T-D1 | host tests + stats | DONE (merged) |
| T-E1 | Skyrim rendering model study → Vita shading plan; Cg shaders: static lit, alpha-test foliage, terrain splat, sky, fog, LOD; compiled offline with register stats | E | — | GXPs compile; doc | DONE (merged; 29 programs) |
| T-F1 | Entity store, player controller, cameras, heightfield/trimesh collision (host-tested) | F | — | host tests | DONE (merged 081fd53) |
| T-F2 | HKX skeleton + spline animation converter, OSKS/OSKA formats, engine/anim sampler | F2 | B1 BSA reader | anims.osk + host tests | DONE (merged; anims.osk 1935 clips) |
| T-F3 | OSKH collision asset from Havok bhk shapes + validator; skinned meshes | B4 | B1 (merged) | collision.osk + skinned OSKM | DONE (merged; collision.osk, actors.osk) |
| T-B3 | Interiors, WhiterunWorld, door links, gameplay records | B3 | B2 (merged) | interiors.osk, records.osk | DONE (merged; interiors.osk, records.osk) |
| T-G1 | OpenSKY + Skyrim-Vita backport + vitaGL (as GXM reference) audit → docs/audit; hardware constraints | G | — | evidence-cited docs | DONE (merged) |
| T-G2 | Vita3K automation (install VPK, run, capture log), ci.sh, bench compare tooling | G | T-G1 | scripts work | DONE (merged) |
| T-L1 | Integration app: world slice on Vita (gfx+asset+world+game) | Lead | A2,B1,B2,C1,D2,F1 | Riverwood renders in Vita3K | DONE (Riverwood renders in Vita3K, EMULATOR) |
| T-H1 | Audio: xwm/wav/fuz conversion, codec decision, Vita mixer + 3D + music streaming | H | C | sounds.osk + engine/audio | DONE (merged) |
| T-S1 | Papyrus PEX reader, script image converter, VM core, VMAD bindings, census | S | B2 ESM | scripts.osk + engine/script | DONE (merged; 10015 scripts, VM host-tested; natives pending) |
| T-W1 | WTHR/CLMT/IMGS/LGTM conversion + time-of-day/weather runtime | W | B2 ESM | env.osk + engine/env | DONE (merged, wired into app) |
| T-E2 | osk-view = CPU reference of Vita shading, LOD, capture+diff harness | E2 | E | benchmark renders | DONE (merged) |
| T-L1a | App layer + osk-sim host driver on real data | Lead | C,D,F | runs | DONE |
| T-V1 | Hardware-calibrated Vita3K fork (hwsim mode, GXM/CPU/mem/storage models) + calibration VPK + CLI | V | — (separate repo) | calibration VPK first; hwsim-run JSON | DONE (repo 9c336ff9; dist/VitaHWCalibration.vpk; awaiting real-Vita calibration run) |

## Wave 3 tasks (base bee2aaf)
| ID | Objective | Agent | Owns | Status |
|---|---|---|---|---|
| T-R1 | REFR collision (OSKH) streaming, OSKX doors/lights, door transitions, interior lighting, point-light selection, portals | R1 | engine/world, engine/app (separate funcs), engine/game/collision (additive) | DONE (merged; portal frustum narrowing, door anim/locks pending) |
| T-B5 | Converter fidelity (effect fade, skip flags, wrap/rim, LOD normals, LOD atlas), sky mesh+textures, interior/Whiterun/actor coverage, bone palettes -> skeleton indices | B5 | tools/oskc, mesh.h/skin.h reserved fields, scripts/convert_*, build_data.sh | DONE (merged; .btt + enable parents + WATR pending) |
| T-E3 | Renderer fidelity: translucent/effect pass, sky dome+clouds, point lights, GPU skinning, Vita3K vs osk-view diff | E3 | engine/gfx, engine/shaders, bench/gxm, docs/visual | DONE (merged) |
| T-F3 | Actors: ACHR placement tables, engine/actor (skeleton+skin+anim, budgeted), head parts, minimal behaviour | F3 | engine/actor (new), engine/anim, tools/oskc actor records | DONE (merged; needs E3 skinned shader for visuals) |
| T-H2 | Soundscape: MUSC/MUST music sequencer, region/weather ambience, emitters, footsteps | H2 | engine/audio (+soundscape) , tools/oskc audio records | RUNNING |
| T-Q1 | Quest/alias module + priority-1 Papyrus natives (stages, aliases, globals, factions, AVs, Enable/Disable, MoveTo) + alias fill data; VM VPK bench | Q1 | engine/quest, engine/script natives | DONE (merged) |
| T-F4 | AI packages (PACK) for townsfolk schedules (sandbox/travel/sleep), creature anim sets, weapon/shield rigid attachments | F4 | engine/actor, tools/oskc | DONE (merged; furniture, conditions, navmesh pending) |
| T-B6 | Tree LOD (.btt) billboards, enable parents (XESP), WATR water, grass placement data | B6 | tools/oskc, world.h/mesh.h additive | DONE (merged) |
| T-O1 | Draw-call reduction: offline per-cell static batching (+ optional mesh LOD), world runtime uses batches; before/after counts | O1 | tools/oskc/batch_*, engine/world draw building | DONE (rejected 2x hypothesis; kept off by default) |
| T-Q2 | Condition evaluation (CTDA), condition alias fills, story manager (SMQN/SMBN/SMEN) events, dialogue topics (DIAL/INFO) + minimal dialogue UI, quest ref state consumed by world/actors | Q2 | engine/quest, engine/dialogue (new), tools/oskc condition/dialogue records | RUNNING |
| T-U1 | Save/load (engine/save, chunked + CRC, atomic), menus (engine/ui: pause, journal, map, settings), title screen | U1 | engine/save, engine/ui (new), app helpers, main_vita glue | DONE (merged) |
| T-P0 | Deterministic benchmark routes, per-run JSON (HOST/EMULATOR/HARDWARE labels), baselines + regression compare, hwsim hook | P0 | engine/app/route.*, bench/routes, bench/baselines, scripts/bench_slice.sh | DONE (merged) |
| T-V2 | Refit hwsim against the first real calibration run (memory hierarchy, syscalls, GPU structure), honest held-out accuracy, calibrated engine prediction | V2 | — (Vita3K-hwsim repo) | fitted default profile + ACCURACY.md | DONE (648518a0; held-out 10.7%; engine GPU 0.53-0.63x HW; cal VPK 0.3.0 rerun pending) |
| T-W2 | Runtime for B6 data: tree LOD billboards, procedural grass module, enable parents (+ quest ref state), water rendering from OSKQ; HUD-off fixed capture mode; osk-view parity fixes | W2 | engine/world (LOD/enable), engine/grass (new), engine/gfx water/billboard | DONE (merged; hardware fill cost unmeasured) |
| T-F5 | NAVM/NAVI navmesh + A* pathfinding, furniture markers (sit/sleep/work) for schedules | F5 | engine/actor, tools/oskc navmesh/furniture, navmesh.osk | DONE (merged) |
| T-G1 | Player body (3rd/1st person), stats + regen, melee combat + damage API, HUD (compass/bars/crosshair) | G1 | engine/game, engine/hud (new), osk_gfx_rect | DONE (merged) |
| T-E4 | GPU state efficiency: terrain sort by layer set + bind cache, shared material UBs, distant terrain LOD texture, per-draw/GPU timing instrumentation | E4 | engine/gfx, engine/shaders, world terrain emission | DONE (merged; H3 LOD texture + fixed layer slots open) |
| T-H3 | Dialogue voice: audio clip duration + voice state API, dialogue lines timed by the real clip, slice voice coverage from the records v1.4 tables (voices_generic.osk) | H3 | engine/audio (API), engine/dialogue, tools/oskc voice_select + osk-audio --slice-voices, build_data.sh stage 8 | DONE (branch t3/dialogue-voice-coverage) |
| T-P2 | riverwood_walk timeout root cause (hwsim/Vita3K) + route robustness (stuck detector, lookahead, arrival gate, interior routes, demo input guard), osk_prof_last_cpu_ms, OskResStats.gpu_alloc_failures, E4 route columns, osk-records drop guard, osk-sim --probe + plan_walk.py | P2 | engine/app/route.*, bench/routes, bench/baselines (walk + interior), engine/core profile getter, engine/asset stats counter, tools/oskc records_guard + main_records, main_host --probe, main_vita demo guard | DONE (merged) |
| T-A1-ACT | Actors: white NPC/head textures (actors_npc_tex.osk), pick/state/armour/talking API, dialogue presence (freeze, face, head look), ACTR/CMBT save chunks, creature collapse, interior ground re-probe, lazy furniture clips, wedged-player collision cache | A1 | engine/actor, scripts/build_actor_tex.sh + build_data.sh stage 4b, engine/save/save.h ids, app.c combat/talk glue, engine/game player.c + collision revision, main_host --save-test | DONE (merged) |
| T-E5 | GPU attribution matrix on hardware (gpu_matrix.txt: fixed poses, 25 gfx debug variants, clean GPU timing, partial-render probe, CSV + report script), static audit (mips, CDRAM placement, depth, scenes), GPU memory: 80 MB CDRAM ladder + residency budgets derived from the pools, texture budget unpins cached meshes | E5 | engine/gfx (debug flags, audit, budgets), engine/app/vita/gpu_matrix.*, main_vita hooks, engine/asset/resource.c evict_for, engine/shaders/dbg_*, scripts/gpu_matrix_report.py, docs/perf/E5_GPU_MATRIX.md | DONE (merged; hardware matrix run pending) |
| T-P1 | Real-hardware performance pass (needs a Vita) | — | — | FIRST RUN DONE 12:40 (bench/hardware/engine_20261208_run1) |
| T-Q3 | Quest/dialogue integration: scene lines only within hearing range, quest load resets VM + globals (STK2 thread save), clock globals follow env, objective alias text + targets + compass markers, journal on quest tables, CLOC/KILL events, three-state ref enable, actors honour quest Disable/MoveTo, traits NPC for conditions | Q3 | engine/quest (+quest_world.c), engine/script (reset, STK2), engine/dialogue, engine/ui journal, engine/world enable, engine/actor hook (small), app.c Q3 block, bench/script replay | DONE (merged) |
| T-I1 | Core item gameplay: inventory model (counts/weight/gold, equip drives combat + player_body), world item pick/take/drop with persistent taken refs, CONT/LVLI/corpse loot (deterministic per-ref seed), inventory + transfer UI (pause menu, SELECT hold), potions/food, INVT/WITM/LOOT save chunks, quest AddItem/RemoveItem/GetItemCount + AIPL | I1 | engine/inventory (new), engine/ui ui_inventory.c, world ref candidate fn, quest item fns, player_body equipment, app.c items block, main_vita glue, rec_lookup ASTR, save ids | DONE (merged) |
| T-S1-STREAM | Streaming texture readiness (task id T-S1 from the lead; T-S1 above is Papyrus): draw-readiness gate (0 white-fallback draws), OSTT mip-tail sidecar + osk-textail, progressive mips + tail downgrade under budget, decayed importance issue order, vertex scale-in, readiness/appear counters + route columns, storage-model sim, riverwood_approach route + ctest | S1 | engine/asset resource/stream, engine/world, engine/app route.c + app.c mount, shared/include/osk/textail.h + pak.h, tools/oskc textail, textures_tail.osk | DONE (merged; read coalescing + hardware check open) |
| T-M1 | Data-driven magic: records v1.5 magic tables (SPEL/MGEF/ENCH/SHOU/WOOP/PROJ/LIGH/ARTO/EXPL), engine/magic (GMST cost/resist, fire and forget + concentration, self/missile/stream/beam/cone, burn, Light, shout cooldown), glow-disc visuals + magic point lights, NPC hit/stagger/knockback/death hooks, spell hands + shout + SELECT+SQUARE magic menu, MAGC save chunk | M1 | shared/include/osk/records_magic.h, tools/oskc/magic_records.*, engine/magic (new), engine/app/app_magic.* (new), small hooks in app.c/main_vita.c/actor/player_body/save.h | DONE (merged) |
| T-P3 | Hardware hitch attribution + interior GPU: HARDWARE run 2 analysed offline (p99 = GPU-timing sample artefact, submit spikes = GPU backpressure -> E6, 12-16 ms log flushes, 8-55 ms game-thread card reads), async log writer, resident record tables, async furniture clips, ALCH kind without name read, clean route GPU samples, ~20 route CSV columns + hitch_attribution, matrix interior pose + point-light/flat-no-blend variants, interior room-marker log | P3 | engine/core log + os thread, engine/platform file counters, engine/gfx stats/debug flag, engine/game rec_lookup, engine/actor furniture, engine/inventory item_db (1 fn), engine/world (log line), engine/app route.c + vita/gpu_matrix.c + main_vita (1 call), scripts/gpu_matrix_report.py + stage_vita_hw.sh, docs/perf/E5_GPU_MATRIX.md | DONE (merged; hardware confirmation pending) |
| T-E6 | Vertex cost (#1 lever after HW run 2): post-transform cache audit (osk-vcache, OSK_VCACHE_STATS), exact weld + cache/fetch order, per-draw point-light programs, terrain band index order, per-mesh LODs (mesh.h v1.5 LOD table, joint attribute-aware simplification, 1 px screen-error selection with hysteresis), litnm tangent-frame normalisation, A/B debug flags + gpu_matrix variants, object-LOD switch override | E6 | tools/oskc mesh + osk-vcache, shared/include/osk/mesh.h (v1.5), engine/gfx (submit/resource/meshlod.h, dbg flags, stats), engine/shaders inc_litnm_vert, engine/app/host (vcache_stats, mock LOD, --pose), gpu_matrix variants, route columns, osk-view --mesh-lod-px, meshes.osk | DONE (branch t3/mesh-cache-optimization; meshes.osk republished; hardware check open) |
