# OpenSK-Vita 60 FPS Optimization Log (`perf/neon-60fps`)

Target: locked 60 FPS (median 16.7 ms, p95/p99 ≤ ~17–18 ms, no recurring 33 ms hitches) on **real PS Vita hardware (HARDWARE)** at native **960×544**, from the opening cart ride through Helgen's dragon attack and deep into Helgen Keep, while:
- preserving exact visual fidelity (shading, shadows, lighting, particles, textures, LOD quality — verified with before/after HARDWARE screenshots),
- **increasing** existing `m3` draw distances (`detail_radius`, `terrain_radius`, `lod_switch_cells`, `lod_radius_cells`, `tree_lod_cells`, `min_screen_px`, `nm_lod_px`, governor culling),
- eliminating fidelity budget cuts (`governor.culled_draws`, `particles.pool_full`, `particles.emitters_full`),
- leaving CPU headroom for a future rigid-body dynamics system.

---

## Baseline (`a7210fcc`, HARDWARE, 960×544, `m3`)

Current `m3` settings (`engine/app/quality.c`):
- `detail_radius = 1`, `terrain_radius = 1`, `lod_switch_cells = {1.0, 2.2, 5.0}`, `lod_radius_cells = 9.0`, `tree_lod_cells = 4.5`, `min_screen_px = 3.0`, `grass_radius = 640`, `grass_max_tris = 2400`, `point_lights_max = 2`, `mesh_lod_px = 2.0`, `nm_lod_px = 512`, `gov_budget_ms = 13.5` (closed-loop `14..20 ms`, `max_px = 56`, `lod_max = 7.0`), `ptc_max = 280`, `ptc_emitters = 18`, `ptc_px = 14000`, `ptc_birth = 0.70`.

### 1. Live Intro Run (`intro.txt=600`, HARDWARE)
Source: `bench/hardware/engine_20261213_1847_a7210fcc_intro_fidelity/log.txt`
- **Cutscene**: `frames=18287`, avg **18.13 ms (55.2 fps)**, p50 **16.7 ms**, p95 **33.3 ms**, p99 **33.4 ms**, max 4064.7 ms, hitches >25 ms: **1,133**, hitches >33 ms: **625**.
- **Post-cutscene**: `frames=15009`, avg **17.70 ms (56.5 fps)**, p50 **16.7 ms**, p95 **33.3 ms**, p99 **33.4 ms**, max 45.7 ms, hitches >25 ms: **921**, hitches >33 ms: **545**.
- **New-game load**: **8.7 s** (hit `8 s` `DOOR_VISUAL_TIMEOUT_S`).
- **Fidelity budget cuts**: `particles.pool_full` x135,027, `governor.culled_draws` x32,150, `particles.emitters_full` x18,166.

### 2. Intense 5 Routes (`bench/routes_intense`, HARDWARE)
Source: `bench/hardware/engine_20261213_1915_a7210fcc_base_a7210fcc_intense5/`

| Route | Avg FPS | Avg ms | p50 ms | p95 ms | p99 ms | Max ms | Late | CPU ms | Submit ms | Draws | Tris | Gov Cull/f | LOD mult |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `dense_forest_shadows` | 59.9 | 16.69 | 16.68 | 17.46 | 18.81 | 33.5 | 4 | 7.56 | 5.19 | 342 | 170,718 | 191.2 | 5.27× |
| `helgen_keep_escape` | 59.9 | 16.68 | 16.68 | 17.45 | 19.31 | 24.5 | 9 | 5.00 | 1.28 | 97 | 101,087 | 0.0 | 1.00× |
| `helgen_post_cutscene` | 59.9 | 16.68 | 16.68 | 17.20 | 19.44 | 22.8 | 3 | 7.31 | 4.20 | 317 | 157,015 | 28.7 | 4.42× |
| `tamriel_highspeed_stream` | 59.5 | 16.79 | 16.68 | 18.70 | 22.52 | 35.7 | 20 | 8.56 | 6.52 | 385 | 164,630 | 133.3 | 6.31× |
| `whiterun_dragonsreach_spin` | 59.8 | 16.74 | 16.68 | 17.46 | 19.63 | 34.6 | 8 | 7.60 | 4.44 | 312 | 161,816 | 75.4 | 4.43× |

### 3. GPU Attribution Matrix + Baseline Screenshots (HARDWARE, governor OFF)
Source: `bench/hardware/engine_20261213_1904_a7210fcc_base_a7210fcc_matrix/`  
Baseline screenshots: `~/OpenSK-Vita-shots/engine_20261213_1904_a7210fcc_base_a7210fcc_matrix/shot_60{0..5}00.bmp`

| Pose | GPU ms | Scene ms | Submit ms | Draws | Tris | Frag ms | VS floor ms | `no_discard` Δ | `unlit_frag` Δ | `no_point_lights` Δ | Notes |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| `helgen_road` | 12.54 | 15.04 | 2.31 | 179 | 117,255 | 6.66 | 4.45 | −3.23 | −4.10 | +0.03 | |
| `helgen_courtyard` | 14.15 | 16.91 | 2.50 | 223 | 120,680 | 7.44 | 4.88 | −2.57 | −5.73 | −0.06 | 0 actors; already 16.91 ms scene! |
| `helgen_escape` | 12.01 | 16.20 | 3.94 | 341 | 157,803 | 4.79 | 5.59 | −1.26 | −4.01 | +0.01 | |
| `whiterun_vista` | 10.49 | 12.51 | 1.81 | 169 | 119,825 | 5.02 | 4.45 | −2.85 | −1.79 | +0.01 | Short `tree_lod=4.5` / `lod_rad=9.0` visible |
| `helgen_keep_1` (`0x5DE24`) | **63.94** | **97.73** | **33.59** | **2,768** | **846,286** | 14.05 | 38.44 | −7.75 | −13.50 | **−18.69** | `rooms 35/35`, PB overflow (`depth_probe=32640`) |
| `helgen_keep_2` (`0x5DE24`) | **41.34** | **64.99** | **23.39** | **1,790** | **594,927** | 11.53 | 26.67 | −8.48 | −9.74 | **−13.07** | `rooms 35/35` through solid stone wall |

---

## Optimization Log

### Change 1: 2D Screen-Space Portal Scissor Culling + Interior Light & Actor Room Culling
- **Why**: In `engine/world/world.c`, `rooms_update()` tested portals against the full un-narrowed camera frustum and unconditionally flood-filled `XLRM` `room_links`. In winding dungeons like Helgen Keep (`0x5DE24`, 35 rooms, 24 portals, 26 `XLRM` links), this marked **35/35 rooms** visible through 15 solid stone walls, producing 2,768 draws / 846k tris / 63.94 ms GPU / 97.73 ms scene + parameter-buffer overflow. In addition, `osk_world_light_candidates()` ignored `W.room_visible`, letting lights from culled rooms fill interior `light_sets`, and interior actors were not tested against `W.room_visible`.
- **What changed**:
  - `engine/world/world.c`, `engine/world/world.h`: Precompute padded 8-corner world-space OBBs for rooms (`+32 u`) and portals (`+24 u`) at interior cell load; traverse portals and `XLRM` links with exact 2D NDC scissor-rect intersection + near-plane edge clipping (with conservative `64 u` / `80 u` near-camera fallbacks and multi-path scissor union). Precompute per-light `light_room` bitmasks (with `radius + 32 u`) and skip culled-room interior lights in `osk_world_light_candidates()`. Expose `osk_world_room_visible_sphere()`.
  - `engine/actor/actor.h`, `engine/actor/actor.c`, `engine/app/app.c`: Wire `osk_actors_set_room_test(osk_world_room_visible_sphere)` so interior actors strictly inside culled rooms skip draw emission.
  - Also fixed a 64-byte USB bulk packet boundary hang in `scripts/vita_usb.py` (`9c41600e`).
- **Tests**: Host `ctest --preset host -j8`: **86/86 passed** (including `test_app_world`).
- **HARDWARE Results** (`gpu_matrix`, same poses & settings, governor OFF; `ch1_portal_keep_shots` & `ch1_portal_keep_attr`):

| Pose | Metric | Before (`a7210fcc`) | After (Change 1) | Delta |
|---|---|---:|---:|---:|
| `helgen_keep_1` | Rooms visible | 35 / 35 | **3 / 35** (−1,629 refs) | **−91.4%** |
| | Draws / Tris | 2,768 / 846,286 | **344 / 151,602** | **−87.6% / −82.1%** |
| | Depth probe words (PB overflow) | 32,640 | **0** | **eliminated** |
| | CPU submit | 33.59 ms | **4.29 ms** | **−87.2%** |
| | **GPU median** | **63.94 ms** | **23.58–23.81 ms** | **−63.1% (−40.3 ms)** |
| | **Scene median** | **97.73 ms** | **28.13–28.34 ms** | **−71.2% (−69.6 ms)** |
| `helgen_keep_2` | Rooms visible | 35 / 35 | **4 / 35** (−1,378 refs) | **−88.6%** |
| | Draws / Tris | 1,790 / 594,927 | **96 / 76,121** | **−94.6% / −87.2%** |
| | CPU submit | 23.39 ms | **1.49 ms** | **−93.6%** |
| | **GPU median** | **41.34 ms** | **19.66–19.70 ms** | **−52.4% (−21.6 ms)** |
| | **Scene median** | **64.99 ms** | **21.35–21.41 ms** | **−67.1% (−43.6 ms)** |

- **Visual parity (HARDWARE screenshots)**:
  - Before: `~/OpenSK-Vita-shots/engine_20261213_1904_a7210fcc_base_a7210fcc_matrix/shot_60400.bmp` (`helgen_keep_1`), `shot_60500.bmp` (`helgen_keep_2`).
  - After: `~/OpenSK-Vita-shots/engine_20261213_1930_9c41600e+_ch1_portal_keep_shots/shot_60000.bmp` (`helgen_keep_1`), `shot_60100.bmp` (`helgen_keep_2`).
  - Inspected side-by-side + 8× amplified diff: **zero missing geometry or pop-out** (even far rooms visible through the iron gate in `helgen_keep_1` and down the corridor in `helgen_keep_2` are intact). Only difference is candle-flicker phase (~5/255 warm/cool ripple around sconces) and the top HUD banner text.
- **Next bottleneck revealed by `ch1_portal_keep_attr`**: With rooms culled, `no_point_lights` drops `helgen_keep_1` to **12.97 ms GPU** (−10.61 ms) and `helgen_keep_2` to **9.39 ms GPU** (−10.31 ms). Point-light shaders alone consume **+10.5 ms** in Helgen Keep due to (1) missing `_nosh` vertex twins on `litnm_pl*` (still running EVSM shadows in interiors!), (2) unconditional 4× `osk_lamp_cone` / `osk_lamp_vec` spotlight divisions even for omni lights (`w == 0`), (3) `lit_pl4_nosh_v` (169 instr) & `litnm_pl2_v` (199 instr) running 4 lights when only 1–2 hit, and (4) `fast_frag` specular regression (`litnm_spec_pl2_fast_f` 61 instr > non-fast 58 instr).
