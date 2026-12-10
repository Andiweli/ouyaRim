# W2 — world rendering: tree LOD, water, grass, enable parents, capture mode

Branch `t3/vita-world-rendering` (rebased on main b01583f). Consumes contract v1.4 landscape data (osk/landscape.h,
B6). No converter or pak changes.

| feature | where | what |
|---|---|---|
| Tree LOD | engine/world/world_landscape.c, shaders/treelod_v.cg | OSKB blocks (OskWorldLodEntry kind 2) within 16 cells are read async (512 KB staging heap, 2 in flight) into one synthetic static mesh per block: 4 verts / 6 indices per tree, submesh 0 = whole block, submesh 1+c = per OskTreeLodCell. Camera-facing expansion in `treelod_v` (vertex `aNormal.x` = side, `aColor.a` = half width), atlas texture alpha-tested with `lit_at_f`. When some cells of a block are loaded at full detail the block emits only the submeshes of the other cells. One draw per visible block (+1 per non-ready cell in mixed blocks). |
| Water | world_landscape.c, gfx_resource.c, water_v.cg | Ready exterior cells with HAS_WATER and a water height above the cell floor get a 4096² 8×8 grid plane at water_height (one synthetic mesh per WATR type). OSKQ (water.osk / interiors) is read at world open; `osk_gfx_set_water_types` maps each type to the existing water material block: shallow/deep/reflection colours, fresnel, opacity, reflectivity, sun specular power/magnitude, noise UV scales of layers 0 and 2, wind-driven scroll (uv/s × frame clock in water_v). Converted .btr water shapes use the world's LOD water type. Still one noise texture fetch, approximate fresnel, no depth/refraction. (Superseded 2026-12-10: see water_f.cg / water_v.cg.) |
| Grass | engine/grass/ (new module) | OSKG expanded per cell quadrant (2048²) when it enters the radius, with osk-view's reference algorithm (same hashes, so the same blades in the same places): async OSKL read for heights/normals/layer weights, one synthetic mesh per quadrant, one submesh per (grass type, source submesh), materials FOLIAGE + ALPHA_TEST + TWO_SIDED. `grass_v` fades blades into the alpha test over the last 256 units. **Density LOD:** each blade gets a hashed tier; chunks whose nearest point is beyond 384 units draw only the tier-0 35 % (two submeshes per group, no rebuild), and over the frame cap the lowest-priority chunks are thinned first (priority = distance from a point 512 units ahead of the camera, so the chunk in front keeps full density), dropped only after that. Budgets (OskGrassConfig, all knobs): radius 1280, fade_band 256, far_density 0.35, density_lod_distance 384, density_scale 1, max_chunks 16, 768 instances / 16k verts per chunk, 1 build per frame, `max_tris_drawn` 12000 per frame (nearest chunks first). Defaults were tightened after the first hardware microbenchmarks (alpha-test ≈ 446 µs per full-screen layer, ~15× opaque; HARDWARE_CONSTRAINTS.md). Water grasses (units_from_water) are skipped like osk-view. |
| Enable parents | engine/world/world_enable.c | Child hidden = parent hidden XOR OPPOSITE; the parent is resolved in its own cell (parent_ref_index), across ready cells by form id, or through the app's ref-state callback (quest `osk_quest_ref_disabled`, wired in app.c), else the child keeps its converted DISABLED flag. Masks are re-evaluated on cell events and every 30 frames while a callback is set. Initially-disabled refs that have an enable parent are now parsed (they can become enabled). O1 batches never contain these refs (batch_build rejects ENABLE_PARENT / PERSISTENT). |
| Capture mode | engine/app/vita/main_vita.c, app.c | `ux0:data/opensk/capture.txt` = `x y z yaw_deg pitch_deg hour weather_hex` (same meaning as osk-view `--pos x,y,z --yaw --pitch --hour --weather`). Free camera pinned to the pose every frame, input ignored, HUD off, weather forced, log line `capture: settled at frame N` once streaming is idle. Window shots via `scripts/vita3k_run.sh --data cap.txt:capture.txt --window-shot N`. Remove capture.txt from the shared ux0 folder afterwards. |

## osk-view ↔ engine/env parity (E3 items 1-3): settled — osk-view follows engine/env
1. **Ambient axis sign:** osk-view `set_dalc` now uses `(X− − X+)/2` like env (DALC colours stored under the opposite
   axis; SkyrimClear's brighter z− colour lights up-facing surfaces). shade_test updated.
2. **Sun ×2.7 (IMGS sunlight scale):** off by default in osk-view (`hdr_scale = false`), `--hdr` restores it. The
   engine has no tonemapper; ×2.7 blows out.
3. **Contrast pivot:** osk-view `grade_mid = -1` = automatic pivot `0.35·(luma(amb) + 0.35·luma(sun unscaled))`, like env.

The engine is unchanged by these: env's reading is the reference, osk-view was the outlier.

## Captures (EMULATOR = Vita3K, not committed; scratch paths in the final report)
Pose B "14336 -22528 -3280 0 -8 12 81a" (meadow south of Whiterun, SkyrimClear 12:00), 960×544 compare after cropping
the 1920×1152 window (title bar 64 px) and scaling 0.5:

| frame | vs osk-view B: PSNR | SSIM-lite | MAE r/g/b |
|---|---|---|---|
| main (before) | 16.25 dB | 0.330 | 26.9 / 28.7 / 30.5 |
| W2 (radius 2048, no cap) | 16.37 dB | 0.325 | 26.5 / 28.2 / 29.6 |
| W2 (radius 1536, 20 k cap) | 16.34 dB | 0.329 | 26.6 / 28.3 / 29.7 |
| W2 final (radius 1280, density LOD, 12 k cap) | 16.30 dB | 0.328 | 27.0 / 28.4 / 29.8 |

Framing matches osk-view; the remaining difference is dominated by a **pre-existing** distant-terrain artefact on main:
pale vertical "curtains" where osk-view draws the far mountains (present in the main capture too, so not W2). Grass
blade placement matches osk-view instance-for-instance by eye; tree LOD billboards appear on the far slopes where
osk-view has them.

Pose A "17500 -53500 4600 30 -15 12 81a" (above Riverwood looking up the valley): main renders an empty valley past
the 5×5 loaded cells; W2 fills it with 21 tree LOD blocks / 1,893 billboards (10 cells hidden where full detail is
loaded). Pixel metrics vs osk-view A: main 17.25 dB / 0.457, W2 16.78 dB / 0.441. That W2 frame still had a Q2 dialogue
subtitle (an ambient line) drawn over it; capture mode now hides it (48933a5). Pixel metrics are not a good measure
here: both the subtitle and denser billboard coverage than osk-view's LOD trees count against W2. osk-view shows the
river through Riverwood, but neither Vita frame shows it clearly, so the 3 water draws at this pose need a closer look
(see issues).

## Remaining issues
- River at pose A: osk-view shows the Riverwood river, but it is not clearly visible in either Vita frame (main or W2;
  W2 reports 3 water draws). Check whether the planes are under the terrain (water height vs bounds) or blend in, and
  whether the river comes from placed water refs rather than cell water.
- Grass chunk build: 583 µs HOST, **7.9 ms EMULATOR** (max, pose B; emulated CPU, not hardware). That is a likely
  hitch on hardware. Move expand + quantise to a job or split it across frames once hardware confirms.
- Distant terrain LOD curtains (pre-existing, main): needs the terrain/LOD owner.
- Water: planes only for cells with full detail data (OSKC water height); the terrain-only ring has no water. Water
  alpha is a constant-opacity approximation (no depth buffer read, no refraction).
- Water grasses are skipped (need the cell water height in the grass module).
- Grass granularity is a 2048² quadrant: density switches per chunk at 384 units (visible thinning step), and the cap can still drop a whole chunk. Tree LOD billboards are alpha-tested too (~2 k cards, small on screen at ≥ 4 cells); measure fill on hardware before adding more. Texture mips of grass / tree atlas / water noise come from the converter and were not verified here (non-mipped minification is 5-8× slower on hardware).
- Synthetic meshes (tree LOD blocks: ~100 trees ≈ 10 KB typical, 1.5 MB worst case; water planes; grass chunks) are allocated through OskGpuApi
  outside the residency manager's budgets; grass reports `gpu_bytes`, tree LOD does not yet.
- Quest ref state is "disabled or unknown": an enabled-by-script ref whose converted flag is DISABLED stays hidden
  unless it has an enable parent that is enabled.
