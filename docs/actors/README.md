# Living NPCs (Agent F3)

ACHR placements + resolved NPC appearance are converted offline into OSKR tables. `engine/actor` spawns the actors
near the camera, animates them with `engine/anim`, runs a small behaviour and emits skinned draw items
(`OskDrawItem.bones`).

## Data flow

```
Skyrim.esm/Update.esm --osk-records--> records.osk (+ F3 tables)  and  actor_records.osk (F3 tables only)
                                       actors_meshes_needed.txt, actors_placements.csv
actors_meshes_needed.txt --osk-skin --list--> actors_npc.osk (OSK_VF_SKINNED + skin extension)
anims.osk (F2): OSKS skeletons + OSKA clips
```

Commands (outputs go to the data directory; write to a temp name, then rename):

```
osk-records --data "<Skyrim>/Data" --out /Users/jwalr/OpenSK-Vita-data/records.osk.tmp && mv ...records.osk.tmp ...records.osk
# writes actor_records.osk atomically on its own (temp + rename)
osk-skin --list /Users/jwalr/OpenSK-Vita-data/actors_meshes_needed.txt \
         --out /Users/jwalr/OpenSK-Vita-data/actors_npc.osk.tmp --report /Users/jwalr/OpenSK-Vita-data/actors_npc_report
mv .../actors_npc.osk.tmp .../actors_npc.osk
```

`actor_records.osk` exists because `records.osk` is rebuilt by other pipelines (B3's script on main). Until this branch is
merged, a records.osk from main has no actor tables. The runtime mounts `actor_records.osk` after records.osk, so either
works. Debug one NPC's resolution with `OSK_ACTOR_DEBUG=<npc form hex> osk-records ...`.

## Formats: `shared/include/osk/actors.h` (proposed, v1)

| Table | Key | Row |
|---|---|---|
| `ACHR` | ACHR ref form id | `OskRecActorRef` 56 B: base, resolved NPC_, cell, world, grid, pos, rot, scale, flags, XESP parent |
| `NPCA` | NPC_ form id | `OskRecNpcLook` 56 B: skeleton (.nif + .hkx keys), race, traits NPC, outfit, height, weight, covered slots, mesh list |
| `ARMA` | ARMA form id | `OskRecArma` 48 B: male/female biped model, BODT, race + additional races, priority, weight slider |
| `HDPT` | HDPT form id | `OskRecHdpt` 24 B: model, type, flags, extra parts |
| `ASTR` | pool | strings for the four tables above |
| `ACTC` (one per world) | `osk_synth_key(RECORDS, 'ACTC', world, 0)` | per-cell `OskRecList` of ACHR ids. Exteriors use key_kind `OSK_REC_KEY_GRID` (2) with `osk_rec_grid_key(gx, gy)`, the grid of the actor's position. Interiors (world 0) are keyed by CELL form id. |

All the appearance rules run offline. NPCA mesh entries are `{key lo, key hi, biped slots, source form}`. The rules:
- Templates: TPLT is followed while ACBS template flag 0x0001 (traits) or 0x0100 (inventory) is set. LVLN templates take
  a deterministic pick seeded by the ACHR id.
- Outfit: DOFT → OTFT items. LVLI entries are expanded: "use all" (LVLF 0x4) gives every entry, otherwise one seeded
  pick. Each ARMO uses the addons whose race (RNAM or additional races) matches, falling back to the race's armour race.
  An addon is skipped when an earlier item already filled its slot (head and hair are excepted).
- Skin: NPC WNAM, or RACE WNAM. A skin addon is dropped when the outfit covers its main slot (head 0x1, body 0x4,
  hands 0x8 or feet 0x80). The skin's head addon is always dropped, because the head comes from FaceGen.
- Head: the FaceGen geometry of the traits NPC (`facegeom/<plugin>/<id>.nif`, only when it exists in the BSAs). Without
  one, the NPC's PNAM head parts are used, plus the race defaults for types not covered, plus HNAM extra parts.
- `_0`/`_1` weight variants: picked by NPC weight (< 50 uses `_0`) when that variant exists.
- Enable state: the ACHR flag 0x800, then the XESP parent chain (with the opposite-parent flag) →
  `OSK_ACTOR_F_DEFAULT_ENABLED`. Quests and scripts are not run.

Skyrim LE stats (`actor_records_report.txt`): 10,512 ACHR, 1,390 initially disabled, 7,862 enabled by default,
2,466 resolved looks (1,965 FaceGen heads, 1 head-part head, 157 without meshes), 2,102 unique skinned meshes, 0 paths
missing from the BSAs, 766 ARMA, 766 HDPT, 35 per-world cell tables. Tables take 1.2 MB; conversion adds about 0.1 s to
osk-records. osk-skin converted 2,091 of 2,102 meshes (184 MB pak, 0.4 s). The 11 failures are static NIFs such as shields.

### Riverwood
Riverwood's townsfolk (Alvor, Sigrid, Gerdur, Hod, Faendal, Sven, Hilde, Orgnar, Delphine...) are placed in their
house and inn interiors. AI packages are what bring them outdoors. Riverwood's exterior cells hold 18 ACHR: six civil-war
guards (three Imperial guards enabled by default, three Stormcloak guards disabled), a wolf, chickens, a cow, the dog
Stump, a horse, a mudcrab, a deer, a troll and two test actors. Only humans, wolves and draugr have an animation set
today; creature skeletons (dog, chicken, cow, horse...) are not in anims.osk yet.

## Runtime: `engine/actor`

API (`engine/actor/actor.h`): `osk_actors_init / update / build_draws / shutdown / stats / debug_info`. App hook:
`actors_frame()` in `engine/app/app.c` (init at the end of `osk_app_init`, update + draws after the world draw list,
shutdown first in `osk_app_shutdown`).

- **Spawning.** At init, the module reads `ACHR`, `NPCA` and the world's `ACTC` table synchronously (1 MB for Tamriel)
  and loads one animation set per skeleton (OSKS + idle + walk clips, about 250 KB total). Each frame it scans the
  `ACTC` cells within the spawn radius (6000) and spawns at most 4 enabled actors per frame, nearest first, into a fixed
  pool (24 by default, 64 max). When the pool is full, a new actor replaces the farthest one if it is at least 512 units
  closer. Actors despawn beyond 7000.
- **Meshes.** `osk_res_mesh_acquire` uploads each mesh to the GPU. The CPU side of each mesh is cached per
  (mesh, skeleton) and shared between actors: two ranged stream reads (OSKM header, then the skin section at
  `reserved[0]`). The cache maps each palette entry to a skeleton bone through the mesh bone name
  (`osk_anim_name_hash` → `osk_anim_skeleton_find`; unknown names bind to the root) and copies its inverse bind. Each
  mesh then needs one `osk_anim_skin_matrices` call over its whole palette array. The submesh palette is
  `pal + palette_first`.
- **Animation.** Each actor samples idle (and walk, blended by walk weight) → model matrices into persistent per-actor
  memory → palettes into frame memory. Work is split into `jobs_per_update` batches (core/jobs). Update rate depends on
  distance: every frame below 1024, every 2nd frame below 2048, every 4th below 4096, every 8th beyond, staggered by
  slot. Offscreen actors are skipped; their clocks keep running.
- **Behaviour.** Actors idle for 3–9 s, then pick a wander target within 384 units of home. A target is accepted only if
  terrain exists there, the slope is reasonable and a raycast at chest height is clear. Walking turns at 2.5 rad/s and
  moves by the walk clip's root motion (82.5 u/s for the male walk, scaled by walk weight and actor scale). Feet follow
  `osk_collision_terrain_height`, and an obstacle or unloaded terrain ahead stops the walk. Within 300 units of the
  player, actors turn to face them (3 rad/s). Actors placed off the terrain (on platforms or bridges) do not wander,
  since the app's collision world only has terrain.
- **Draws.** Each resident skinned submesh becomes one `OskDrawItem`. Its pass, shader and material come from the
  residency manager, `world` is the actor's 3x4 matrix (Rz(-heading) · scale, position) and `bones` is the submesh
  palette. Static attachments such as shields are counted as `meshes_failed` and not drawn.

## Head parts: the "~120 unit offset" (B4 open issue): resolved, no fix needed

The standard formula `M_b = Pose_model[bone] · inv_bind[b]` with B4's inverse bind (`NiSkinData bone transform ·
inverse(shape world)`) places FaceGen head parts correctly. The 120-unit error B4 measured comes from the bind check,
not from skinning:

- FaceGen NIFs (`BSFaceGenNiNodeSkinned`) store the skull mesh in model space: shape world = T(0, -1.55, 120.34),
  vertices baked at z 109..132. Hair, eyes, brows and mouth are stored in head-bone-local space, with identity shape
  transforms and vertices at z -3..12. Their bone nodes inside the NIF are dummies at the origin.
- B4's check 1 uses those dummy node transforms as the bind pose, so the skull comes out 120 units low. Check 2 compares
  the skinned result with the head-local vertex positions, so hair and eyes come out 120 units high. In both cases the
  reference is what is wrong.
- Verified through the runtime path (`test_actor_data`): the guards' FaceGen meshes, CPU-skinned with the actual
  runtime palettes in the current pose, give skinned z 103..134 for every submesh (skull, hair, beard, eyes, brows,
  mouth). The body and helmet top is z ≈ 143. Captures:
  `OpenSK-Vita-data/captures/f3_actor_0001b744_cpu_skinned.png` (front and side views, helmet removed so the face parts
  show).

So head parts need no rigid-attach fallback. One side effect: the OSKM header bounds and sphere of FaceGen meshes
are wrong (centred near the origin, not on the head). The actor module culls with its own actor sphere, so nothing
else should use those bounds for skinned meshes.

## Measurements

All HOST numbers: Apple M4 Pro, `test_actor_data`, Whiterun market, 24-actor pool, every visible actor animated every
frame (LOD disabled), 99-bone human skeletons, idle plus walk blend while walking:

| | inline (1 thread) | 4 jobs on 2 workers |
|---|---|---|
| `osk_actors_update` per frame (24 actors) | 29.8 µs | 24.5 µs wall |
| anim + palette job time per frame (sum) | 26.9 µs | 35.0 µs (summed over workers) |
| per animated actor (pose + 99 model matrices + ~112 palette matrices) | **1.12 µs** | 1.46 µs |
| `osk_actors_build_draws` (427 draws, 2,689 palette bones) | 1.2 µs | 1.4 µs |

On HOST the job split barely pays at this size. The work per batch is about 7 µs, which is close to the cost of waking
a worker. On the Vita (cores 1 and 2) it should pay off, because the per-actor cost is expected to be 10–20× the M4's,
but that has not been measured. Riverwood (HOST, real data, mock GPU): 3 human guards active, 15/15 skinned meshes
resident (plus 3 shields that are not skinned), 55 skinned draws per frame, 339 palette bones per frame.

EMULATOR (Vita3K, correctness only, `scripts/vita3k_run.sh`, before E3's skinned shader): with records.osk,
actor_records.osk, anims.osk and a Riverwood subset of actors_npc.osk (32 meshes, 2.6 MB), the app initialised the
actor module (4 animation sets, 2.4 MB). It spawned the 3 Imperial guards at the default spawn. gfx created all 15
skinned meshes (the static bring-up program is the fallback for the skinned layout), and the app kept running through
frame 601 (about 20 s), at which point the runner stopped it on the marker. The guards stand behind the spawn camera,
so nothing was drawn (visible 0). Vita3K logged `|C| handle_access_violation ... write protected region` at boot,
before any actor mesh loaded. The lead's earlier slice runs (build/vita3k_results/slice1..5) log the same lines, so
they were not caused by this change. No visual check yet; that needs E3's skinned shader and a camera facing the actors.

Memory: tables 0.96 MB (ACHR 630 KB, NPCA 283 KB, ACTC 45 KB), skin heap 1 MB (8 slots used in Riverwood), model
matrices 24 × 6 KB, job poses 8 × 2 × 8.3 KB, clips and skeletons about 250 KB. That is 2.4 MB under `OSK_MEM_ACTORS`.

## Open issues / next
- AI packages (sandbox, travel, sleep schedule) are what bring Riverwood's townsfolk out of their interiors. PACK isn't
  converted.
- Creature animation sets (dog, chicken, cow, horse, deer, mudcrab, troll) need `osk-anim` skeleton/project lines.
  Draugr needs its idle clip name.
- Weapons and shields: static NIFs attached to the WEAPON/SHIELD nodes. Draw them rigidly with
  `world · model[bone]`; the same mechanism would cover any rigid attachment.
- ACHR is loaded whole (630 KB). A per-world ACHR split, or rows stored inline in ACTC, would cut that to roughly 70 KB
  for Tamriel.
- Actor-vs-static collision: the app's collision world only holds terrain.
- `records.osk` vs `actor_records.osk`: once this branch is merged and records.osk is rebuilt, actor_records.osk is
  redundant but harmless.

# Inhabited Riverwood (Agent F4): AI packages, schedules, locomotion, attachments

## Data (all in `actor_records.osk` and records.osk; contract `shared/include/osk/packages.h`, proposed v1)

| Table | Key | Row |
|---|---|---|
| `PACK` | PACK form id | `OskRecPackage` 48 B: procedure class (template chain resolved: Sleep > Eat > Sit > Sandbox > UseIdleMarker > Patrol > Wander > Follow/Escort > Travel > Wait), PSDT schedule (month, day of week, date, hour, minute, duration), preferred speed, PLDT location + PTDA target as stored, condition list (4 u32 each, not evaluated), flags (conditions, quest-stage/running = false at game start, alias, template) |
| `ASCH` | ACHR form id | `OskRecActorSched` 16 B + entries of 8 u32 (`OskRecSchedEntry`): the actor's packages in priority order (NPC PKID after the TPLT "use AI packages" chain, then the DPLT default list) with the location RESOLVED per actor: near reference, in cell (own cell = placement, other interiors = the teleport marker of a door into the cell, exterior cells = cell centre), near editor location, near linked ref (XLKR). Rows only for actors that change cell or move > 1024 u. |
| `ADOR` | door REFR form id | `OskDoorLink` (osk/cell_ext.h, `ref_index` = 0xFFFF) for every XTEL door touching a cell a schedule uses, both directions. Door A's cell = partner's destination; A's approach point = the partner's teleport marker. |
| `ATTA` | NPC_ form id | `OskRecList` of 4 u32: static mesh key, bone name hash (`WeaponSword`, `WeaponDagger`, `WeaponAxe`, `WeaponMace`, `WeaponBack`, `WeaponBow`, `WeaponCrossBow`), WEAP form: the weapon the actor fights with, rolled once from its inventory and outfit (template chain through levelled NPC lists, levelled item lists; INTERFACES.md "What an actor fights with"). Then a shield (`SHIELD`, ARMO), ammunition (no mesh, no bone, AMMO) and a staff (mesh, no bone: in the hand while it is used) when it has them. People who look like another NPC_ but carry other things have a row of their own. |
| `BODY` | NPC_ form id (the one that gives the look) | as `NPCA`, for everybody a levelled list can give: skin and head without clothes, which are added from the outfit picked in the game (records v10; INTERFACES.md "Who somebody from a levelled list is") |

Skyrim LE (`records_report.txt`): 1,777 packages used (507 with conditions, 254 of those quest stage/running), 1,273
scheduled actors (3,980 entries, 6 unresolved alias/missing-ref entries dropped), 824 door links over 265 cells, 1,932
NPC looks with a sheathed weapon, 112 static attachment meshes. Tables: ASCH 153 KB, PACK 104 KB, ADOR 46 KB, ATTA 53 KB.

Static attachments (weapons + NPCA shields, which are static NIFs) are converted from `actors_static_needed.txt`:
```
osk-mesh --list actors_static_needed.txt --out actors_static.osk.tmp --report <scratch>/actors_static_report \
         --textures --tex-out actors_static_tex.osk.tmp     # then rename both; NOTE: osk-mesh also writes
                                                            # <outdir>/textures_referenced.txt: pass --outdir <scratch>
```
84 meshes (2.6 MB) + 245 textures (28 MB, includes unused 1st-person shield textures: trim later).

Creature animation sets (`tools/oskc/anim_build.cpp` default list): dog (canine clips, wolf rig), deer (elk uses the deer
skeleton), horse, cow, goat, chicken, hare, mudcrab, troll: skeleton + behaviour project (root motion) + idle/walk/run/
turn clips only (+0.45 MB in anims.osk). Draugr uses `mtidle`/`mtforward`/`mtfastforward`/`mtturn*90`.

## Runtime (`engine/actor/actor.c` + `engine/actor/schedule.{h,c}`)

- **Package selection** (`osk_sched_pick`): first entry whose schedule covers the game time (hour -1 = always; window
  [hour:minute, +duration), duration 0 = 1 h; day-of-week classes 7..10) and that is runnable. Conditional packages are
  skipped (`OskActorConfig.run_conditional_packages` = 0): the NPC falls through to its unconditional routine. Packages
  without a location only run for "here" activities (sandbox/wander/wait/eat/sit/sleep/idle marker); location-less
  travel/carry packages (destination inside the procedure) are skipped.
- **Low simulation** (`osk_sched_sim_step`): every scheduled actor keeps (location, position, package) while not in the
  pool; 64 re-evaluated per update, all of them on a clock jump. An unloaded actor moves to its package location at
  once. Arriving where the player is, at a spot in view: it appears at the door exit leading into the player's location
  (e.g. comes out of its house) and walks over once loaded; with no door, it waits until the spot is out of view.
  Despawning writes the actor's position back (unscheduled actors: 64-entry ring of last positions).
- **Loaded actors**: package re-checked every 2 s. Same location: walk to the package location (`TRAVEL_HOME`), then
  wander around it (radius: PLDT radius clamped 128..1024; sleep/sit/eat/wait/idle marker: 64, no furniture yet).
  Other location: walk to the door approach point (`osk_sched_route`, one hop) and go through, i.e. leave the pool and
  hand over to the low simulation at the door exit; no door route: vanish once out of view for 0.5 s. A travelling actor
  out of view for 1 s, or blocked for 3 s while out of view, skips the walk ("teleport when out of view").
- **Location** follows engine/world each update (`osk_world_mode` / `osk_world_current_form`), so door transitions
  (R1) despawn everyone and spawn the new location's actors: interiors use the ACTC world-0 row of the cell (no radius)
  plus scheduled actors whose state is there; WhiterunWorld etc. load their ACTC on entry. No app change needed.
  `osk_actors_set_location` overrides (tests). Ground: terrain height, else a static-collision ray down (interiors).
- **Game time**: `OskFrameView.time_of_day` (engine/env fills it) unless `osk_actors_set_game_time(hour, day)`.
  `start_day_of_week` (day of week of GameDaysPassed 0) defaults to 0 = Sundas: not verified against the game.
- **Locomotion**: idle, walk and run sampled phase-synchronised and blended by speed (`run_w`); ground speed = the
  clips' root-motion speeds (male walk 82 u/s, run 351 u/s; wolf 75/563; horse 125/455; deer 170/833...). Package speed
  0 walk, 1 jog (run_w 0.45), 2 run, 3 fast walk; travel > 1500 u jogs at least. Turning in place: when the target is
  > 1 rad off while standing, the turn clip (left/right, looped, playback scaled to 1.5 rad/s minimum) plays while the
  heading rotates; facing the player also uses it.
- **Anim events**: `osk_actors_set_event_callback(fn, user)` receives the locomotion clip events of actors within
  `event_radius` (2048) with walk weight > 0.3: `fn(user, ref_id, "FootLeft"/"FootRight"/..., feet pos)`, main thread.
- **Rigid attachments**: ATTA weapons + NPCA shield entries (biped 0x200 without body) are acquired as static meshes and
  emitted as normal draw items with `world = actor_world * model[bone]`, `bones = NULL` (no renderer change).

### Riverwood townsfolk (verified on real data, `test_actor_data` riverwood_schedules)
| NPC | 12:00 | 21:30 | 23:30 |
|---|---|---|---|
| Alvor | forge, Riverwood exterior (AlvorWork8x12) | Sleeping Giant Inn (AlvorTavernPackage21x2) | home, Alvor and Sigrid's House 0x133C8 |
| Sigrid | garden (SigridHoeGarden8x8) | home | home (DefaultSleepEditorLoc22x7) |
| Gerdur | home (GerdurEatHome12x1; work 7-19 otherwise) | home | home (GerdurSleepHome22x9) |
| Hod | sawmill (HodSawmillSandbox8x11) | inn (HodSleepingGiant19x3) | Gerdur's house 0x133C7 |
| Faendal | lumber mill area (FaendalWork7x12) | home | home 0x133CA (FaendalSleepHome23x5) |
| Sven | inn (SvenPlayInn10x16) | inn | inn (until 02:00, then home) |
Camilla works inside the Riverwood Trader 8-18 (CamillaWorkTrader8x10), spends 18-22 at the Sleeping Giant
(CamillaSleeplingGiant18x4) and sleeps at home; her 22:00 Riverwood walk is a location-less patrol and is skipped. Lucan
stays in the Trader: his only cross-cell package (LucanRiverwoodEatInn20x4) is conditional. Guards patrol (packages near
linked refs) in the exterior.

## Measurements (all HOST: Apple M4 Pro, real data, mock GPU)
| | |
|---|---|
| `osk_sched_pick`, 5 entries (synthetic) | 14 ns / call |
| low simulation, 64 actors / update (steady) | 2–4 µs |
| low simulation, clock jump: all 731 default-enabled scheduled actors | 64 µs (76 µs whole update) |
| `osk_actors_update`, Riverwood noon, 15 active (9 scheduled), 10 visible | 11–16 µs |
| Whiterun bench 24 actors (noon, spawn radius 16000), inline | 13.4 µs update, 1.06 µs per animated actor |
| same, 4 jobs on 2 workers | 24.4 µs update (job wake-up dominates at this size) |
Memory added under `OSK_MEM_ACTORS`: PACK+ASCH+ADOR+ATTA 335 KB, ACTC world 0 24 KB, sims 1,273 × 36 B = 46 KB.

EMULATOR (Vita3K, correctness only, `scripts/vita3k_run.sh --seconds 75`, with E3's skinned shader): all actor paks
mounted (incl. `actors_static*.osk`), 13 anim sets, 731 scheduled actors (3,973 KB under actors). Ran to the runner
timeout (frame 1801, no crash). Riverwood at 12.3h: 16 active (9 scheduled), 50 meshes ready, 0 failed; the window
shot shows an NPC on the road plus a chicken. The 3 `handle_access_violation ... write protected region` lines at boot
also appear in E3's GXM-only runs (not actor-related). No timing claims from the emulator.

## Open issues (F4)
- Conditions are not evaluated: conditional packages are skipped (quest-stage ones are false at game start anyway,
  `OSK_PACKF_COND_STATIC_FALSE`). Next: GetIsID / GetGlobalValue / GetInCurrentLoc / weather, and quest state from Q1.
- No furniture/idle-marker use (sit, sleep in bed, eat at a table, forge work): actors stand near the spot. Needs
  furniture refs + their markers (and sit/sleep clips).
- Travel inside a location is a straight walk with obstacle stop (no navmesh); blocked visible travellers wait, then snap
  when out of view. Interiors only walk where static collision gives ground under them.
- Unloaded actors move instantly (no travel time on the way); a door hop for loaded actors is one hop at a time.
- `start_day_of_week` unverified; month/date filters are stored but not applied (day count only).
- Weapon/shield placement relies on the static NIF origin matching the skeleton node (true for Skyrim weapons/shields);
  scabbards are part of the weapon NIF and always drawn. Torches at night are not modelled.
- `actors_static_tex.osk` is 28 MB because it includes every texture of the 84 NIFs (1st-person shield variants too).

# Navmesh paths + furniture (Agent F5)

## Data: `navmesh.osk` (contract `shared/include/osk/navmesh.h`, proposed v1)

One OSKR-typed payload per cell (pak type `OSK_ASSET_RECORDS`, key `osk_nav_cell_key(world, cell)`: exteriors
`(WRLD, osk_rec_grid_key(gx, gy))`, interiors `(0, CELL)`), magic `OSKN`:

| Section | Row | Notes |
|---|---|---|
| `OskNavMeshInfo` | 24 B | source NAVM form ids and their triangle / vertex ranges (all NAVMs of a cell are merged) |
| vertices | 12 B | world space |
| `OskNavTri` | 20 B | 3 u16 vertices, NVNM flags (preferred 0x40, water 0x200, door 0x400), 3 neighbours: `>= 0` local, `-1` none, `<= -2` external link |
| `OskNavLink` | 24 B | external edge: target cell payload + payload-local triangle (resolved offline from the NVNM edge link's NAVM + triangle) |
| `OskNavDoor` | 8 B | NVNM door triangles: door REFR (the 'ADOR' key) + triangle in front of it |
| `OskNavFurn` | 36 B | furniture REFR: base FURN, position, heading, kind (`OSK_FURN_*`), XOWN owner, flags, marker range |
| `OskNavMarker` | 24 B | world position + heading of each `BSFurnitureMarkerNode` entry, type (sit 1 / sleep 2 / lean 4), entry bits, nearest triangle |
| grid | u32 | 256-unit XY buckets of triangles (point location) |

Converter: `osk-navmesh --data <Skyrim/Data> [--out navmesh.osk] [--interiors-pak interiors.osk] [--cells ...]
[--world EDID:minx:maxx:miny:maxy] [--no-door-interiors]`. Default region = Tamriel x 0..11, y -13..0, WhiterunWorld
x 4..7, y -3..0, the interiors in `interiors.osk`, plus every interior whose teleport door leads out of those cells
(2 hops: houses, shops, basements, where scheduled NPCs live). `scripts/build_data.sh` stage `OSK_SKIP_NAVMESH`.

Verified NVNM layout (Skyrim LE v12, `navmesh_convert.cpp` header): edge links and door triangles are 10 bytes each;
every converted NAVM passes the "bounds block encloses the vertices + indices in range" check (0 failures of 420).
Edge links name the neighbouring NAVM + triangle, so cross-cell connectivity needs no NAVI; NAVI is only counted.
Markers: offsets in the furniture NIF's root space, rotated with the REFR matrix; world heading = REFR rot z + marker
heading, facing `(sin h, cos h)`: 390 sit markers have their front entry point on the navmesh with that convention
vs 128 with the opposite one. Classification of the FURN kind uses EDID + model + keyword EDIDs (e.g. Riverwood's
`CraftingBlacksmithForgeWR` = forge, `CraftingBlacksmithSharpeningWheel`, `WoodChoppingBlock`, `CraftingTanningRackMarker`).

Stats (Skyrim LE, `navmesh_report.txt`): 198 cell payloads, 420 NAVM, 75,139 triangles, 64,521 vertices, 3.7 MB;
169,463 internal edges, 4,695 external links resolved, 416 unresolved (target NAVM outside the region); 136 door
triangles; 887 furniture refs / 1,086 markers (chairs 482, benches 119, beds 142, bedrolls 18, lean 61, forge 4,
grindstone 5, chopping blocks 10, tanning 5, cooking 27, alchemy 8, enchanting 3, workbench 3); 0.8 s.

## Runtime: `engine/actor/nav.{h,c}` + actor.c

- **Residency**: interiors load their payload synchronously in `osk_nav_set_location` (behind the door fade);
  exteriors stream the 5x5 cells around the camera via asset/stream (2 requests per update, cells beyond radius+1
  dropped). 32 slots.
- **A\***: node = triangle entered through an edge midpoint, cost = distance x (0.8 preferred, 3 water), heuristic =
  straight distance; crosses cells through resolved links. One incremental search at a time, `expansions_per_frame`
  (1024) per `osk_nav_update`, 4000 max per query, node pool 4096 (hash 8192). Corridor cache (16, by start/goal
  triangle). Funnel string pulling over portals shrunk by the agent radius (24), then a navmesh segment walk drops
  waypoints a straight line can skip (A* over midpoints does not always find the corridor holding the straight line).
  Main thread: at these costs a job worker would not pay (see measurements).
- **Steering** (actor.c): every move (`move_to`) asks for a ticket; the actor waits (max 2 s, then walks straight)
  and follows up to 16 waypoints (re-plans from the last one if the path was longer). Local avoidance: steer away
  from other actors within 90 units ahead. On a navmesh path the static-collision probe is not used (the navmesh
  already routes around statics); ground = terrain/collision, or the navmesh height where they disagree by > 24 u
  (platforms, porches, bridges). Wander targets are navmesh points. Travel to door approach points and package
  locations uses paths; "teleport when out of view" is unchanged.
- **Furniture**: per package class: sleep -> beds/bedrolls (whole cell inside; own bed by XOWN preferred), sit/eat ->
  chairs/benches, sandbox -> by lot between seats, idle markers, work stations and a stroll within the sandbox radius
  (see "Idle markers" below). One reservation per marker (96 slots, cleared on location change). The actor paths to the enter
  pose (the enter clip's root motion undone from the marker; clips without root motion: one step out on the entry
  side), turns, plays enter -> loop -> exit (sandbox: `furn_stay`, 35-100 s; sleep/sit: until the package changes, then stands up
  and follows the new package). Nobody looking for 1 s: it appears in place directly. Clips (all already in
  anims.osk via F2's wildcard lines, no list change needed): chair front/left/right, bed left/right, bedroll, wall /
  table / rail lean, forge, anvil, grindstone, chopping, tanning, cooking, alchemy, enchanting; 51 per sex, shared
  folder clips loaded once for both human sets. Sit loops whose pelvis sits above the root keep the root on the
  floor under the marker; beds use the marker height.

### Verified on real data (`test_actor_data`, HOST)
| When / where | Furniture in use |
|---|---|
| Riverwood 12:00 | Alvor at the tanning rack by his forge, Faendal at a woodchopping block, Hod leaning on a rail, a townsperson at the second tanning rack |
| Sleeping Giant Inn 21:30 | Hod and another patron on benches, Sven on a chair, Delphine/Orgnar-side lean marker; Alvor stands up when his tavern package ends |
| Gerdur's house 23:30 | Gerdur asleep in her bed (z 37 = mattress) |
Riverwood noon: 34 path requests, 34 paths, 0 failures; Alvor walks home along the porch boardwalk at night.

### Measurements (HOST, Apple M4 Pro, `test_actor_nav` / `test_actor_data`, 3 runs)
| | |
|---|---|
| inn (379 tris): 290 queries between furniture entry points | 14-15 us mean, 34-46 us max |
| Riverwood (20 cells, 9,469 tris): 30 queries, 22 across cell borders | 54-64 us mean, 223-244 us max |
| 30 tickets at once, budget 1024 expansions/update | drained in 17 updates, `osk_nav_update` 86-95 us mean, 108-122 us max |
| `osk_actors_update` Riverwood noon, 15 active, paths + furniture + avoidance | 21 us (F4: 11-16 us) |
| memory (OSK_MEM_ACTORS) | nav pools 104 KB, resident Riverwood payloads 459 KB, furniture clips ~3 MB (actor total 6.9 MB, was 4.0 MB) |

## Open issues (F5)
- (Resolved by A1: furniture clips now load on first use.) Furniture clips are loaded at init for both human sets (~3 MB): load them on first use per kind (stream) or only
  the kinds present in the current location.
- Enter/exit poses are interpolated from the clip's total root motion (no per-frame root motion), and there is no
  crossfade between enter -> loop -> exit, so small pops are possible. Anim objects (mug, spoon, axe, hammer) are not
  attached. Bench "behind" entries use the chair front-enter clip.
- No crowd avoidance beyond a separation steer; actors do not re-plan around a blocking actor.
- Doors: paths end at the ADOR approach point; NVNM door triangles are stored but not yet used to pick doors.
- Idle markers (IDLM) are in navmesh.osk with the furniture (`OSK_FURN_MARKER`, owner and "ignored by sandbox" included). What is
  done at each is `kFurnBase` + `kFurnClips` in actor.c. People about a place (sandbox) draw lots as the original does
  (`sandbox_did`, TESV.exe 0x5cffb0 / 0x5d1820 / 0x5993c0): every seat, marker and workplace about and one stroll, by the weight of
  its kind, which falls to 1 once done and grows by 1 with each other choice. `OSK_SANDBOX_TRACE=1` logs each choice. UseIdleMarker
  packages and the stops of a patrol use their marker too. Clips unused for 90 s are dropped (`furn_trim`).
- The workbench/smelter use the forge hammering clip.
- Exterior navmesh is streamed 5x5 around the camera; scheduled actors farther away walk straight / teleport.

# Actor rendering, presence, persistence (Agent A1, T-A1-ACT, 2026-12-08)

## White NPCs / player head: root cause and fix
- Every NPC (Hod, Alvor, guards) and the player's FaceGen head drew with the renderer's white default texture, because
  their textures were never packed. `actors_npc.osk` (2,091 meshes) references 920 textures. Stage 4 of
  build_data.sh overwrote `actors_textures_referenced.txt` with the 49 textures of the default actor set only, so
  `textures.osk` held just those. The result was 759 unique textures missing (8,706 diffuse and 9,358 normal material
  slots, 1,970 of 2,091 meshes). The player head is FaceGen `0001bcd8.nif` from actors_npc.osk: 7 of its 8 materials
  were missing. The helmet and body textures in player_skin.osk were all present (the helmet's second material is an
  EFFECT using black.dds).
- Fix: `scripts/build_actor_tex.sh` (also stage 4b of build_data.sh) collects the NPC texture list with osk-skin and
  packs it with osk-tex (hero cap `OSK_ACTOR_TEX_HERO_CAP`, default 512) into a new **actors_npc_tex.osk**
  (108 MB, published atomically). The actor module mounts it after actors_npc.osk (mount count ~21 of 24).
- `test_actor_data` checks texture coverage of every loaded Riverwood actor mesh: 43 meshes, 228 texture refs,
  0 missing. The only unresolved key left in the pak is the source-broken `textures/nor` (36 normal-slot refs).
- **Re-stage the Vita** with actors_npc_tex.osk (Vita3K: symlink in ux0:data/opensk, already added).

## API (engine/actor/actor.h, additive)
- `osk_actors_pick(origin, dir, range, flags, out)`: ray against each actor's vertical capsule (fitted to the pose,
  radius 18-70 u). `OSK_ACTOR_PICK_CONE` also accepts actors within 25° of the ray; direct hits rank first, then
  distance. `OSK_ACTOR_PICK_DEAD` includes corpses. Returns ref id, npc id, distance, position and heading.
- `osk_actors_get(ref, OskActorState*)`, `osk_actors_list(out, cap)`, `osk_actors_position(ref, pos, heading)`,
  `osk_actors_is_dead(ref)`: pose-free state (position, heading, scale, capsule, world/cell, loaded, dead, combat,
  talking). app.c now uses these for talk, targeting, combat capsules and the dialogue speaker position, instead of
  the debug info call.
- `osk_actors_set_talking(ref, listener)` and `osk_actors_talking()`: dialogue presence (see below).
- `osk_actors_armor(ref, &rating, &pieces, &shield)`: armour rating summed from the actor's outfit, using a map from
  ARMA (worn addon) to ARMO rating that prefers unenchanted, non-template ARMO. For example, Riverwood guard
  0001B743 has 51 (3 pieces) and Alvor has 0. Used as the NPC's `def.armor_rating` in combat.
- `osk_actors_save_bound()`, `osk_actors_save(buf, cap)`, `osk_actors_load(data, size)`: the save chunk `ACTR` v1
  (docs/save/SAVE_FORMAT.md).
- `OskActorStats` gained `furn_clip_sets`, `furn_clip_bytes`, `mem_bytes`, `armor_map` and `talking`.

## Behaviour
- **Dialogue:**
  - The app masks player input (movement and combat) while a dialogue view is open.
  - The speaker stops its package and stands. Its body turns to the player at 3 rad/s, and its neck (40%) and head
    (60%) turn the remaining yaw, clamped to ±1.2 rad, by rotating the bone subtrees.
  - A seated speaker keeps the furniture pose and only turns its head.
  - When the conversation ends, the package resumes. In the test, a walking Riverwood actor (0001B747) walked 157 u in the 10 s after
    talking and 0 u during it.
- **Creatures without a death clip:** they roll onto their side over 0.7 s and stay there, instead of standing idle.
  This also applies when they respawn dead and on load.
- **Interior ground:** actors re-probe ground against static collision every second when they are off terrain, which
  is what F5 request 3 asked for (accepted within 48 u). Chasing uses the same probe.
- **Furniture clips:**
  - Clips now load the first time a kind is used, at most one kind per update, and the male and female sets share
    clips that are the same file.
  - At startup only keys are resolved; everything is freed on location change.
  - This resolves the F5 open issue "~3 MB at init".
- F4's double count of the record tables in the tracked memory is fixed.

## Measurements
HOST, Apple M4 Pro, `test_actor_data` `a1_measure` (actor module alone, real data, mock GPU, inline jobs). Each value
is the mean of 600 frames after 40 s of warm-up; three runs each. The baseline is f5de356 with the same measurement
code.

| | before (f5de356) | after (A1) |
|---|---|---|
| Riverwood 12:00, `osk_actors_update` | 18.6 / 18.7 / 19.5 us (anim 8.7-9.1) | 18.1 / 18.4 / 19.2 us (anim 7.3-7.8) |
| Riverwood 12:00, active / visible / animated | 15 / 11 / 5 | 15 / 10 / 4 |
| Riverwood 12:00, OSK_MEM_ACTORS | 7,896 KB | 5,629 KB (4 furniture uses loaded, 660 KB of clips) |
| Sleeping Giant Inn 21:30, `osk_actors_update` | 10.5 / 11.2 / 10.6 us | 12.3 / 12.3 / 12.2 us |
| Sleeping Giant Inn 21:30, OSK_MEM_ACTORS | 7,453 KB | 4,724 KB (309 KB of clips) |

- The baseline memory includes F4's double count (~359 KB). The real furniture saving is about 1.9 MB at Riverwood and
  about 2.4 MB in the inn.
- The inn's update is about 1.5 us higher. The causes are behaviour differences and the look-at; this has not been
  profiled.
- EMULATOR (Vita3K, correctness only): see the T-A1-ACT progress line in HANDOFF.md.

### Wedged player (P2 HARDWARE finding: game zone 1.65 -> 5.35 ms)
- **Cause:** engine/game/player.c. A player pushing into a prop repeats the whole blocked ground move every substep:
  the flat slide, the step-up sweep, a second slide and the snap probe.
  - HOST counters on the old walk route: 16 capsule sweeps over 1,334 triangles per frame wedged, against 4 sweeps
    over ~150 triangles running.
- **Fix:** a blocked-move cache in OskPlayer.
  - When a ground move made no progress, the answer is reused while the start position, the move, the capsule and
    the collision world are unchanged.
  - `osk_collision_revision()` is new; it changes when terrain or instances are added or removed.
  - Bit-identical inputs reuse the answer exactly. Near-identical inputs (stick jitter) reuse it for at most
    4 substeps.
- **Result (HOST, osk-sim, old walk route `ad06e78:bench/routes/riverwood_walk.route`, warm runs):** the `game` zone
  went from 0.0647 to 0.0072-0.0073 ms while wedged; while running it stayed 0.022-0.023 ms. The player path is
  frame-identical to before.
- `test_game_player` `test_blocked_cache` checks four things:
  - the cache is bit-identical to recomputing over 300 frames in a V corner;
  - it gets more than 200 hits;
  - stick jitter does not move the player;
  - removing a wall drops the cache.
- HARDWARE has not been re-measured.

## Open issues (A1)
- The look-at rotates only the neck and head about world +Z (yaw). There is no pitch toward the listener's eye height.
- Saved positions cover loaded actors and the 64-entry remember ring. Scheduled actors that walked away are restored
  through their schedule simulation, not their exact spot.
- The NPC armour map uses ARMA → first matching ARMO, so a shared addon (for example a guard armour variant) can pick a
  sibling's rating.
- actors_npc_tex.osk is 108 MB at a hero cap of 512. The Vita budget for it has not been checked on hardware.

# Character shading (T-CHARS, 2026-12-09)

Lead report on NPC_ 00035533 (ref 00035534, Riverwood porch, brown farm dress): grey-green untinted hair and brows, pale
grey face, a neck seam, white flecks on the clothing, skin showing through the dress when seated. Contract changes:
INTERFACES.md "Actor shading (T-CHARS)". Formulas are reconstructions of Skyrim's BSLightingShader from the public
Community Shaders project (package/Shaders/Lighting.hlsl); no OpenSKY code was used.

## Root causes and fixes
1. **Hair / brows (type 6).** The converter never read the type-specific trailing fields of BSLightingShaderProperty,
   so the hair tint was lost and the hair drew vertex colour x texture. Skyrim uses the vertex colour as a tint MASK:
   `colour *= lerp(1, tint, vc.g)`. Data check: a FaceGen hair NIF's tint is exactly 2 x the NPC's HCLF colour / 255
   (her HCLF = CLFM 000A0437 #464b55, NIF tint 0.549/0.588/0.667). Fix: all trailing fields parsed (types 1, 5, 6, 7,
   11, 14, 16) with a consumed-size check, tint stored as mesh v1.6 tint bytes, new `lit_skin_hair_v`; head-part looks
   (no FaceGen NIF) take the HCLF colour per draw.
2. **Face (type 4).** The FaceGen tint texture (texture set slot 6, facegendata/facetint/...) was never packed nor
   sampled, and model-space-normal (`_msn`) skinned shapes fell back to the vertex-lit program. Fix: class FACEGEN,
   `litnm_skin_msn_v + litnm_facegen_f`: `(c*c + 2*t*c*(1-c)) * 3.984375*(detail + 1/255)`.
3. **Neck seam (type 5).** Body/hands are SKIN with FaceGen_RGB_Tint: Skyrim tints them with the NPC's QNAM skin
   colour (`c*c + 2*T*c*(1-c)`); we drew the raw texture while the face carried the facetint. Fix: NPCA look row
   `skin_color`, per-draw `OskDrawItem.actor_tint` -> `uTint`, `litnm_skin_(msn_)tint_v + litnm_tint_f`.
4. **Normal-less MSN shapes (found while measuring).** FaceGen heads, bodies and hands have no vertex normals in the
   NIF (they use the model-space map); osk-skin wrote (0,0,1) for every vertex, so the old vertex-lit path lit whole
   heads as if facing the noon sun (flat, white, warm) and the new path's ambient was wrong. Fix: `smooth_normals`
   (area-weighted, welded across UV seams); 1,622 of 2,091 NPC meshes affected. Check (HOST, real data): generated
   normals vs the decoded `_msn` (n = tex.xzy*2-1): mean dot 0.989 on the dress BODY, 0.70 on the elder head (sampled
   against the non-elder map); the other axis conventions score 0.07-0.29.
5. **White flecks (issue 4): diagnosed, not changed.** EMULATOR: single Vita pixels of neutral light grey
   (e.g. 152,144,132) at the sleeve cuffs / bodice, flickering frame to frame, identical in the old and new builds. The
   dress shell 'Farm02FBodyLarge' is alpha-tested (threshold 128, double-sided, DXT3); its alpha map has frayed hems and
   cuffs plus isolated specks, and its RGB is dark brown everywhere (no white texels, so no colour bleed). The flecks
   are those holes showing the bright background (chair, sunlit wall). Options if wanted: coverage-preserving alpha
   mips in osk-tex, or a lower threshold for clothing.
6. **Skin through the dress when seated (issue 5): diagnosed, not changed.** The patches are her hands (fingers
   visible) and the dress's internal BODY wrists resting on the lap and partly sunk into the skirt shell; the dress
   covers body slot 32 so the naked body is not drawn, and its alpha map is opaque over the lap. Interpenetration of
   the sit idle pose with the skirt weights; present before and after.

## Evidence (EMULATOR, Vita3K, muted; captures in the agent scratchpad only, never committed)
Route `chars_closeup` (free camera, hour 12, weather 0x81A), old build e428a65 + stock paks vs this branch + paks in
`~/OpenSK-Vita-data-chars`:
- Hair: beige-grey -> dark grey-blue (her HCLF); top-of-head samples 149,138,120 -> 89,86,78.
- Face: before = flat, bright, warm (every vertex lit as facing up into the sun), face vs neck mismatch. After =
  per-pixel normal-mapped face (nose, lips, eye sockets visible), no face/neck seam, facetint + detail combined.
  In shade she now takes the same cool ambient as every surface under the porch (cheek chroma 0.348/0.337/0.315 vs
  wall 0.336/0.351/0.312); upward-facing skin (chest) stays warm. Predicted albedo from the textures (HOST, CPU
  reference): cheek ~0.47/0.41/0.38.
- Program creation (log): `litnm_skin_msn_v + litnm_facegen_f`, `litnm_skin_msn_tint_v + litnm_tint_f`,
  `litnm_skin_tint_v + litnm_tint_f` and pl2 twins for layout 3; no program errors. Route frame avg 33.33 ms in both
  builds (Vita3K, correctness only, not performance).

## GPU cost (PREDICTED from gxpstat instruction counts; HARDWARE not measured)
| program | before | after |
|---|---|---|
| head / body / hands vertex | lit_skin_v 87 | litnm_skin_msn_v 109, litnm_skin_msn_tint_v 110 (pl2: 160/161) |
| head fragment | lit_f 7, 1 texture | litnm_facegen_f 23, 4 textures (pl2 44) |
| body / hands fragment | lit_f 7, 1 texture | litnm_tint_f 22, 2 textures (pl2 42) |
| hair vertex | lit_skin_v 87 | lit_skin_hair_v 89 (pl4 166) |
Per draw: +16 B vertex default buffer (uTint) on skin/hair draws. Data: actors_npc_tex.osk 108 -> 173 MB (1,422
facetints + 5 detail maps added); mesh paks unchanged in size.

## Open gaps
- (T-CHARS2 below adds soft lighting, `_S` specular, eye cubemaps and facetint tails.) Skin in shade lacks Skyrim's soft lighting (wrap through the `_sk` subsurface map, SLSF2 Soft_Lighting) and rim
  lighting, which keep Skyrim skin warm away from the sun. FaceGen specular (`_S` map) is not used.
- Eyes (type 16) draw without the eye cubemap reflection; mouth/teeth are plain lit.
- textures_tail.osk has no low tails for the new facetints (they load whole).
- HARDWARE look and cost not measured.

# Skin soft light, skin specular, eye glint (T-CHARS2, 2026-12-09)

Lead/user report after T-CHARS: skin (face, neck, hands) reads ashen grey, no eye glint. Contract changes: INTERFACES.md
"Actor shading v1.8 (T-CHARS2)". Reference: Skyrim LE's own pixel shaders (Skyrim - Shaders.bsa, lighting techniques
FaceGen p800c07, SkinTint pa00c07, Eye p2000c01), disassembled locally from the user's install. Only the formulas were
reconstructed; nothing was copied from OpenSKY or other engines.

## What Skyrim does (disassembly)
- FaceGen / SkinTint: `light = sun*sat(n.L) + soft + DirectionalAmbient(n) + Emit`, with
  `soft = sat(smoothstep(sat((n.L + w)/(1 + w))) - smoothstep(sat(n.L))) * sun * _sk.rgb`
  (w = LightingEffect1, 0.3-0.4 on vanilla skin). `colour = base*light*vc + pow(sat(n.H), gloss) * sun * _s.r *
  SpecularStrength * SpecularColor`. The MSN alpha is NOT used. SkinTint also scales base by (1.01172, 0.996094, 1.01172).
- Eye (type 16, Eye_Environment_Mapping): the soft term and specular as above, plus
  `texCUBE(EyeCubeMap, reflect(V about the eye normal)) * lerp(normal.a, EnvMask.r, ...) * env scale`, added times
  the same diffuse light.

## Root cause of the grey skin
1. **Missing terms (fixed).** T-CHARS never converted or bound the `_sk` subsurface map (slot 2) or the `_s` specular
   map (slot 7), so skin had no soft light and no sheen. Formula, tint and gamma matched Skyrim already (the tint is
   T-CHARS' CPU-checked formula; the engine works in gamma space like Skyrim LE).
2. **Hand/body `_s` comes from the race skin TXST, not the NIF (fixed).** femalehands_1.nif has no slot 7. Skyrim.esm's skin
   TXST records pair `FemaleHands_1_sk.dds` with `FemaleHands_1_S.dds`, so the converter uses the `_sk` sibling
   `<name>_s.dds` when slot 7 is empty. A missing `_s` means no specular. The first EMULATOR "after" run used
   alpha 255 for a missing map, which gave chrome-like hands: fixed.
3. **What remains is lighting, not skin shading (not changed, outside this task).** At 12:00 the SkyrimClear sun is
   nearly overhead (0.264,-0.254,0.931). Her face front has n.L of about -0.36, so Skyrim's formula gives about zero soft
   light there: the face front is lit by the directional ambient only. That ambient is strongly cyan in the weather data
   (wall facing east 105,145,151). Base albedo of the cheek (HOST, textures + FaceGen formula) is about 0.46/0.40/0.37;
   times the cyan ambient it is about 0.19/0.23/0.22 before grading, i.e. neutral-cyan. Skyrim also scales the sun by the
   imagespace HDR sunlight scale (2.70 at noon, not applied here: docs/env/WEATHER_NOTES.md), which makes the sun,
   the soft light and the specular about 2.7x stronger against the ambient on lit skin. Candidates for env work:
   apply the HDR sunlight scale (global look change), and re-check the DALC colours against the PC game.

## Implementation
- Converter: per skin material (types 4/5 with Soft/Rim lighting or MSN+Specular), one derived RGBA8 texture
  `<sk>|<s>`: rgb = `_sk`, a = `_s` red (0 without one), level 0 = larger source capped at 256, full box mip chain
  (`tools/oskc/subspec.cpp`; osk-tex builds it from both BSA entries). Type 16 with the eye flag: class EYE, cube in
  `env_key`, mask in `env_mask_key`. `--no-subsurface` (osk-mesh / osk-skin) writes pre-v1.8 materials.
- Runtime: `OskMaterialTextures.extra` (5th material dependency), 12 new programs (`*_ss_*`, `litnm_skin_eye_v`,
  `litnm_eye_f`). The soft-light multiplier and the specular half-vector are computed per vertex; the fragment does
  one more fetch, a multiply-add and the specular pow. The eye cube lookup uses a per-vertex world reflection vector
  (non-dependent fetch). The eye program is used only when the cube texture is resident.
- A/B switches: `ux0:data/opensk/gfx_skinss_off` (skin back to the T-CHARS programs), `gfx_eyeenv_off` (eyes back to
  litnm). Logged at boot: `T-CHARS2 skin soft light + specular on|OFF ..., eye env map on|OFF`.
- Mip tails: rebuilding `textures_tail.osk` with the new actors_npc_tex.osk gives the facetints and the derived
  textures low tails (7,734 tails, before 6,269).

## Data (personal use, never committed; new dir ~/OpenSK-Vita-data-chars2 only)
```
B=build/host/tools/oskc; O=~/OpenSK-Vita-data-chars2; C=~/OpenSK-Vita-data-chars; D="<Skyrim>/Data"
cp $C/actors_meshes_needed.txt $O/
$B/osk-skin --outdir <s>/npc --data "$D" --list $O/actors_meshes_needed.txt --anims ~/OpenSK-Vita-data/anims.osk \
    --out $O/actors_npc.osk --report $O/actors_npc_report
$B/osk-skin --outdir <s>/def --data "$D" --default-set --anims ~/OpenSK-Vita-data/anims.osk --out $O/actors.osk
$B/osk-skin --outdir <s>/pl --data "$D" --list tools/oskc/lists/player_meshes.txt --out $O/player_skin.osk \
    --report $O/player_skin_report
cat <s>/{npc,def,pl}/actors_textures_referenced.txt | sort -u > $O/actors_npc_textures_referenced.txt
$B/osk-tex --outdir <s>/tex --data "$D" --list $O/actors_npc_textures_referenced.txt --cap hero=512 \
    --out $O/actors_npc_tex.osk --report $O/actors_npc_tex_report
$B/osk-textail --out $O/textures_tail.osk ~/OpenSK-Vita-data/actors_static_tex.osk $O/actors_npc_tex.osk \
    ~/OpenSK-Vita-data/textures.osk
```
Stage: actors_npc.osk, actors_npc_tex.osk (181 MB; 2,389 textures, 25 derived RGBA8), actors.osk, player_skin.osk,
textures_tail.osk from the new dir, plus T-CHARS' actor_records.osk (~/OpenSK-Vita-data-chars). The EMULATOR runs used
a private folder `ux0:data/opensk_chars2/` (symlinks) selected by `ux0:data/opensk/data_root.txt` for the run only.

## Evidence (EMULATOR, Vita3K muted; captures in the agent scratchpad only)
Same build and data, A/B with the two trigger files, route `chars2_closeup` (NPC_ 00035533 seated on the Riverwood
porch, hour 12, SkyrimClear); window shots at 38/41/44 s, 30x30 window-pixel patches:

| patch | before (T-CHARS shading) | after (T-CHARS2) |
|---|---|---|
| cheek, 38 s | 64.4, 63.7, 57.6 | 67.9, 65.9, 59.3 |
| cheek, 41 s | 62.5, 60.8, 54.2 | 66.1, 62.9, 56.0 |
| cheek, 44 s | 59.4, 57.6, 50.1 | 61.0, 58.4, 50.9 |
| back of hand, 38 s | 44.2, 41.6, 34.8 | 47.3, 43.4, 36.4 |
| back of hand, 41 s | 45.3, 41.5, 34.3 | 47.3, 42.4, 35.1 |

- Skin is slightly brighter and warmer (R +1.6..+3.6, R-B +0.8..+1.8 levels). The face front stays mostly ambient-lit (see root cause 3).
- Eyes: before = flat dark irises; after = a small light catchlight in each eye in every close-up frame.
- Hands/chest: soft sheen from `_s`; no chrome highlights after the missing-`_s` fix.
- Log: all 7 new program pairs created, no program errors; the route ran 1,801 frames in all runs (frame avg 33.33 ms
  in Vita3K: correctness only, not performance).

## Cost (PREDICTED from gxpstat; HARDWARE not measured)
| program | before (T-CHARS) | after |
|---|---|---|
| head fragment | litnm_facegen_f 23 instr, 4 tex (pl2 44) | litnm_facegen_ss_f 35, 5 tex (pl2 55) |
| body / hands fragment | litnm_tint_f 22, 2 tex (pl2 42) | litnm_tint_ss_f 34, 3 tex (pl2 55) |
| skin vertex | litnm_skin_msn_v 109 / msn_tint 110 (pl2 161) | *_ss_v 149 / 150 (pl2 201/202) |
| eye vertex / fragment | litnm_skin_msn_v 109 / litnm_f 17, 2 tex | litnm_skin_eye_v 137 / litnm_eye_f 32, 4 tex (cube non-dependent) |

About +12 fragment instructions and +1 fetch per skin pixel. A close-up face filling 10 % of the 960x544 screen
(~52k px) adds about 0.6 M instructions per frame. Crowds at normal distance cover far fewer pixels. Data:
+25 derived RGBA8 textures (~0.35 MB each with mips).

## Open gaps
- Apply the HDR sunlight scale and re-check the DALC colours (env).
- Rim lighting (SLSF2 Rim_Lighting, not set on vanilla skin) is not implemented.
- No shadows on actors, so the soft-light terminator follows the unshadowed sun.
- HARDWARE look and cost not measured.
