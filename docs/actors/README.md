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
