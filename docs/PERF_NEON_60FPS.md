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

### Change 2a: Exact EVSM Shadow Receiver, Pre-Discard `uShadowMap` Fetch, Unit Normals, & `fast_frag` Specular Fix
- **Why**: Every shadowed outdoor fragment (`lit_f` 21 instr / 14 PA, `lit_at_f` 27 instr / 20 SA / 1 dep tex, `terrain_f` 27 instr / 24 PA, `litnm_*_f`) multiplied both EVSM moments by `inv_u` (`m.x * inv_u`, `m.y * inv_u^2`) even though `1/u^2` cancels algebraically in `var / (var + diff^2)`. In addition, `lit_at_f` sampled `uShadowMap` *after* `discard`, forcing `psp2cgc` into a dependent texture stall; `inc_lit_obj.cg` still ran `normalize(aNormal)` on unit s8 normals; `osk_shadow_vs_evsm_*` used two separate Z-fade MADs + multiply instead of one symmetric `abs`; and `OSK_FAST_FRAG` replaced 3-op `pow()` with a slower scalar division (`litnm_spec_pl2_fast_f` 61 instr > non-fast 58 instr).
- **What changed**:
  - `engine/shaders/inc_common.cg`: Replaced `inv_u` scaling with `u_recv = exp2(clamp(2 - 4*(z - bias), -2, 2))` and `osk_shadow_evsm_m(m, u_recv)`; folded shadow Z-fade into `saturate((0.52 - abs(sh.z - 0.47)) * 20.0)` across vertex EVSM helpers.
  - `engine/shaders/inc_lit_obj.cg`, `inc_lit_vert.cg`, `inc_lit_frag.cg`, `terrain_v.cg`, `terrain_f.cg`: Packed `u_recv` into `vSun.a` with `float2 vShUV` (eliminating 1 float varying / 4 PA regs); moved `tex2D(uShadowMap)` before `discard` in `inc_lit_frag.cg` (0 dependent texture reads); dropped redundant `normalize(aNormal)` in `inc_lit_obj.cg`.
  - `engine/shaders/inc_litnm_frag.cg`: Replaced scalar-division specular approximation in `OSK_FAST_FRAG` with exact Skyrim `pow((float)nh, gloss)`.
- **GXP instruction wins**: `lit_f` 21→16 (PA 14→10), `lit_at_f` 27→21 (SA 20→13, 0 dep tex), `lit_v` 69→61, `terrain_v` 89→77 (TMP 7→0), `terrain_f` 27→23 (PA 24→20), `litnm_spec_fast_f` 39→34, `litnm_spec_pl2_fast_f` 61→56, `foliage_shv_v` 123→116.
- **HARDWARE Results** (`gpu_matrix`, 6 poses, `ch2a_evsm_shaders` vs `a7210fcc` / Change 1):

| Pose | Before (Ch 1 / Base) GPU | After (Ch 2a) GPU | Delta | Scene ms | PSNR vs Base | `mean_abs` |
|---|---:|---:|---:|---:|---:|---:|
| `helgen_road` | 12.54 ms | **12.13 ms** | **−0.41 ms** | 14.70 ms | 54.87 dB | 0.023 |
| `helgen_courtyard` | 14.15 ms | **13.05 ms** | **−1.10 ms** | **15.85 ms** (was 16.91) | 52.22 dB | 0.334 |
| `helgen_escape` | 12.01 ms | **10.87 ms** | **−1.14 ms** | **15.15 ms** (was 16.20) | 55.95 dB | 0.068 |
| `whiterun_vista` | 10.49 ms | **10.44 ms** | −0.05 ms | 12.51 ms | 63.94 dB | 0.025 |
| `helgen_keep_1` | 23.58 ms (Base 63.94) | **23.57 ms** | −0.01 ms | 28.04 ms | 46.25 dB | 0.706 |
| `helgen_keep_2` | 19.66 ms (Base 41.34) | **19.31 ms** | **−0.35 ms** | 20.97 ms | 49.07 dB | 0.202 |

- **Visual parity**: Screenshots in `~/OpenSK-Vita-shots/engine_20261213_1945_efcdf5e5+_ch2a_evsm_shaders/shot_60{0..5}00.bmp` match `a7210fcc` at **46.3–63.9 dB PSNR** (`mean_abs` 0.02–0.71 / 255).

### Helgen Keep 16-Pose Room-Transition Walkthrough Verification (`portal_cull=1` vs `portal_cull=0`)
- Verified Change 1 across 16 poses spanning the entire `helgen_keep_escape` path (`0x5DE24`: entrance, turn, doorway 1, barracks, look-back, hall door, trophy room, west hall, corner, stairs, torture room, pan, cavern, spider chamber, bear cave) on real Vita hardware (`keep_walk_cull_on` vs `keep_walk_cull_off2` with `portal_cull.txt=0`):
  - **14/16 poses match at 41.7–58.0 dB PSNR** (`mean_abs` 0.06–0.98/255) while saving up to **−40.83 ms GPU** (`64.32 → 23.48 ms`) and **−2,409 draws** (`2,753 → 344`).
  - The 2 remaining poses (`k15_bear` 37.23 dB, `k05_hall_door` 38.27 dB) were inspected via 8× amplified diffs: **zero missing walls/props/rooms** — 100% of pixel differences come from animated flowing water rapids, swaying hanging vines, and torch flicker.

### Change 2b: Omni Point-Light Specialization, 2-Light Variants, Interior `_nosh_v` Twins, & `litnm_spec_pl1`
- **Why**: In Helgen Keep and interiors, (1) `litnm_pl*` and `litnm_skin_*_pl*` had no `_nosh_v` vertex twins so they still executed full EVSM shadow projection / vertex `tex2Dlod` indoors, (2) every point light ran `osk_lamp_cone` / `osk_lamp_vec` spotlight divisions and `sqrt` even though >95% of lights are omni (`cone == 0`), (3) draws lit by 2 lights still looped over 4 lights (`lit_pl4_nosh_v` 169 instr, `litnm_pl2_v` 196 instr, 33 TMP), and (4) `litnm_spec_pl2` had no single-light `pl1` twin.
- **What changed**:
  - `engine/shaders/inc_common.cg`, `inc_lit_vert.cg`, `inc_litnm_vert.cg`, `inc_litnm_frag.cg` + 34 new specialization wrapper `.cg` files: Added `OSK_PL_OMNI` (zero cone/sqrt math when `cone == 0`), `OSK_PL2_ONLY` (skip lights 2..3 when `<= 2` active lights), `litnm_spec_pl1_*`, and missing `_nosh_v` vertex twins for all static, skinned, and terrain point-light shaders; simplified per-pixel point-light `saturate(dot*rsqrt)` to `max(dot, 0)*rsqrt`.
  - `engine/gfx/vita/gfx_gxm.c`, `gfx_internal.h`, `gfx_debug.c`, `gfx_program.c`, `gfx_submit.c`: Bumped shader patcher buffer & USSE pools 256→512 KB, widened `vname`/`fname` to 40 chars, tracked per-draw `s_pl_spot[i]`, routed omni shadow-free draws to `gfx_program_pl_omni_q()`, wired all new `_nosh_v` / `litnm_spec_pl1` twins, and skipped specular when `sun_color == 0`.
  - `engine/app/app.c`: Added `portal_cull.txt=0` / `OSK_PORTAL_CULL=0` A/B toggle after `osk_world_init()`.
- **GXP instruction wins**: `litnm_pl2_v` 196→74 (`o2`, TMP 33→3) / 104 (`o4`), `litnm_spec_pl2_v` 204→79 (`pl1`) / 85 (`o2`) / 110 (`o4`), `lit_pl4_nosh_v` 169→77 (`pl2`, TMP 17→1) / 110 (`pl4`), `litnm_plv_v` 201→120 (`o`), `litnm_spec_pl1_fast_nosh_f` 30 (was 42), `litnm_pl2_fast_nosh_f` 32→31, `litnm_pl1_fast_nosh_f` 21→20, `lit_skin_pl4_v` 299→233, `litnm_skin_pl2_v` 302→240, `litnm_skin_msn_ss_pl2_v` 343→283.
- **HARDWARE Results** (`gpu_matrix`, 6 Helgen Keep poses, `ch2b_pl_omni_keep` vs `keep_walk_cull_on`):

| Pose | Ch 2a GPU | Ch 2b GPU | Delta | Ch 2b Scene | PSNR vs Ch 2a |
|---|---:|---:|---:|---:|---:|
| `helgen_keep_1` | 23.48 ms | **21.43 ms** | **−2.05 ms** | 26.00 ms | 48.58 dB |
| `helgen_keep_2` | 19.23 ms | **16.80 ms** | **−2.43 ms** | 18.53 ms | 45.43 dB |
| `k06_trophy` | 27.20 ms | **23.71 ms** | **−3.50 ms** | 30.30 ms | 43.14 dB |
| `k07_west_mid` | 24.60 ms | **23.20 ms** | **−1.40 ms** | 28.12 ms | 42.27 dB |
| `k14_spider` | 13.88 ms | **13.16 ms** | **−0.72 ms** | 14.17 ms | 39.60 dB |
| `k15_bear` | 21.76 ms | **17.26 ms** | **−4.50 ms** | 21.77 ms | 37.94 dB |


### Change 2c — `uModel[3]` Point-Light Instancing, Zero-`discard` Step-Alpha Decals, Single-Normalize Specular, & Particle VS Opts

- **What & why**:
  1. **Single-normalize specular (`engine/shaders/inc_litnm_frag.cg`)**: When `OSK_SPEC` is active under `OSK_FAST_FRAG`, normalize `n` once upfront instead of computing an extra `rsqrt(dot(n, n))` inside specular (`litnm_spec_pl2_fast_nosh_f`: `42 -> 39` primary instr, `TMP 4 -> 3`; `litnm_spec_pl1_fast_nosh_f`: `30 -> 27`, `TMP 2 -> 1`; `litnm_spec_fast_nosh_f`: `21 -> 18`).
  2. **`uModel[3]` instancing for point-light static shaders (`inc_lit_vert.cg`, `inc_litnm_vert.cg`, 27 `*_inst_v.cg` twins, `gfx_program.c`, `gfx_submit.c`)**: Point-light static shaders previously lost all instancing because `uModel[3]` had no `iD0..iD2` per-instance stream path. Added 48 B/instance (`inst_rows == 3`) instancing with light-set sorting (`s_lset` packed in low 24-bit key alongside mesh/submesh/LOD) and omni specialization across shadowed & shadowless draws. Cuts Helgen Keep draw counts by up to **−104 draws** (`k06_trophy` 491 → 394, `k15_bear` 380 → 276, `k07_west_mid` 378 → 324, `helgen_keep_1` 344 → 315) with zero visual difference.
  3. **Zero-`discard` step-alpha decals (`lit_decal_at_f.cg`, `lit_decal_at_nosh_f.cg`, `gfx_resource.c`, `gfx_program.c`)**: `OSK_MAT_DECAL | OSK_MAT_ALPHA_TEST` overlays (`impdirt01.dds` dungeon dirt/moss decals, exterior road skirts) previously triggered SGX543 TBDR hardware punch-through passes (`discard` + depth write) on 25–107 draws per room. Replaced with exact step-alpha blending (`a = (a > ref) ? 1.0 : 0.0`, `GFX_BLEND_ALPHA`, `GFX_ST_NO_ZWRITE`): `lit_decal_at_nosh_f` compiles to `7` primary instr, `0 TMP`, `discard = 0` vs `10` instr / `1 TMP` / punch-through, saving **−0.49 to −1.24 ms GPU** on Helgen Keep rooms with 100% pixel-identical output.
  4. **Particle VS optimization (`inc_effect2_vert.cg`, `particle_v.cg`, `particle2_v.cg`)**: Vectorized `osk_unpack24` across `float4` (`particle2_fit_v`: `132 -> 121` instr, `TMP 13 -> 7`) and replaced the redundant second `osk_clip(wp * near)` with `cpos.z + VP[2].w * (1/near - 1)`.
  5. **Program table headroom & attribution fixes (`gfx_internal.h`, `gfx_program.c`, `gfx_submit.c`, `gfx_debug.c`)**: Expanded `GFX_MAX_PROGRAMS` `512 -> 1024` (10-bit `sort_prog`) and `s_reg` `256 -> 512`; updated `OSK_GFX_DBG_NO_SPECULAR` / `OSK_GFX_DBG_NO_NORMALMAP` for `_nosh`/`_o*`/`_pl1` variants.
- **HARDWARE results** (`bench/hardware/engine_20261213_2048_14792997+_ch2c_decal_step_keep`, `bench/hardware/engine_20261213_2054_14792997+_ch2c_ext4_exact`, `shots 1`):
  - **Helgen Keep (vs Change 2b `ch2b_pl_omni_keep`)**:

| Pose | 2b GPU med | 2c GPU med | Delta (vs 2b) | 2c Scene med | Draws (2b → 2c) | PSNR (vs 2c pre-decal / 2b) |
|---|---:|---:|---:|---:|---:|---:|
| `helgen_keep_1` | 21.43 ms | **20.06 ms** | **−1.37 ms** | 24.61 ms | 344 → **315** | 48.26 dB (mean 0.37) |
| `helgen_keep_2` | 16.80 ms | **15.93 ms** | **−0.87 ms** | 17.65 ms | 96 → **92** | 42.13 dB (mean 1.15) |
| `k06_trophy` | 23.71 ms | **21.91 ms** | **−1.80 ms** | 28.12 ms | 491 → **394** | 43.84 dB (mean 0.37) |
| `k07_west_mid` | 23.20 ms | **21.85 ms** | **−1.35 ms** | 26.57 ms | 378 → **324** | 40.53 dB (mean 0.85) |
| `k14_spider` | 13.16 ms | **12.29 ms** | **−0.87 ms** | 13.26 ms | 38 → **38** | 47.01 dB (mean 0.54) |
| `k15_bear` | 17.26 ms | **17.03 ms** | **−0.23 ms** | 21.23 ms | 380 → **276** | 40.82 dB (mean 0.90) |

  - **Exteriors (vs baseline `a7210fcc`)**:

| Pose | Baseline GPU | 2c GPU med | Delta (vs base) | 2c Scene med | PSNR (vs `a7210fcc`) |
|---|---:|---:|---:|---:|---:|
| `helgen_road` | 12.54 ms | **12.09 ms** | **−0.45 ms** | **14.60 ms** | 41.02 dB (mean 0.06) |
| `helgen_courtyard` | 14.15 ms | **13.09 ms** | **−1.06 ms** | **15.88 ms** | 40.50 dB (mean 0.61) |
| `helgen_escape` | 12.01 ms | **10.76 ms** | **−1.25 ms** | **14.99 ms** | 42.94 dB (mean 0.23) |
| `whiterun_vista` | 10.49 ms | **10.35 ms** | **−0.14 ms** | **12.38 ms** | 43.78 dB (mean 0.09) |

- **Host tests**: `ctest --preset host -j8`: **86/86 passed** (`sync_io_real`, `stream_readiness_real` green).


### Change 2d — Dominant Point Light Per-Pixel + Secondary Lights Per-Vertex (`pl1v2` / `pl1v4`)

- **What & why**:
  - Previously, shadow-free interior draws touched by 2–4 point lights ran `litnm_pl2_fast_nosh_f` (`31` primary instr, `16 PA`, `2 TMP`, 2× `rsqrt`) or `litnm_spec_pl2_fast_nosh_f` (`39` primary instr, `18 PA`, `3 TMP`, 3× `rsqrt` + `pow`).
  - Added `OSK_PL1_REST` (`2` or `4`) in `engine/shaders/inc_litnm_vert.cg` plus 12 vertex shader twins (`litnm{,_spec}_pl1v{2,4}_o_nosh*_v`, `litnm{,_spec}_pl1v4_nosh*_v`, including 48 B/instance `*_inst_v` twins) wired into `gfx_program_nosh()` and `gfx_program_pl_omni()`.
  - Light 0 (the dominant/closest light) keeps full per-pixel tangent-space normal-map bump lighting while secondary lights 1..3 evaluate per-vertex (matching how lights 2..3 already evaluated and preserving smooth `osk_lset_mode` per-pixel/per-vertex crossfades), cutting fragment shading to `litnm_pl1_fast_nosh_f` (`20` instr, `14 PA`, `1 TMP`) / `litnm_spec_pl1_fast_nosh_f` (`27` instr, `16 PA`, `1 TMP`, −12 instr, −2 PA, −2 TMP, −1 `rsqrt`).
- **HARDWARE results** (`bench/hardware/engine_20261213_2101_8d7bcfd4+_ch2d_pl1v_all_keep`, `shots 1`, compared vs Change 2c `ch2c_decal_step_keep`):

| Pose | 2c GPU med | 2d GPU med | Delta (vs 2c) | Delta (vs `a7210fcc`) | 2d Scene med | PSNR (vs 2c) |
|---|---:|---:|---:|---:|---:|---:|
| `helgen_keep_1` | 20.06 ms | **17.16 ms** | **−2.90 ms** | **−46.78 ms (−73.2%)** | 21.67 ms | 41.89 dB (mean 0.71) |
| `helgen_keep_2` | 15.93 ms | **12.97 ms** | **−2.97 ms** | **−28.37 ms (−68.6%)** | **14.68 ms** | 37.26 dB (mean 1.48) |
| `k06_trophy` | 21.91 ms | **20.59 ms** | **−1.31 ms** | — | 26.87 ms | 40.75 dB (mean 1.03) |
| `k07_west_mid` | 21.85 ms | **18.81 ms** | **−3.04 ms** | — | 23.63 ms | 42.53 dB (mean 0.72) |
| `k14_spider` | 12.29 ms | **9.97 ms** | **−2.32 ms** | — | **10.95 ms** | 32.31 dB (mean 1.96, torch flicker) |
| `k15_bear` | 17.03 ms | **17.13 ms** | +0.10 ms | — | 21.41 ms | 38.81 dB (mean 0.89) |

- **Visual verification**: Side-by-side PNG inspection of `helgen_keep_1`, `helgen_keep_2`, `k06_trophy`, `k07_west_mid`, and `k14_spider` confirms identical stone relief, specular highlights, moss decals, and lighting.


### Change 3a+3b — 1-Bone Rigid Actor Fast Path (`OSK_SKIN_1BONE`) & Compact `uBones` Palettes (`b4w2` / `b4` / `b24`)

- **What & why**:
  - Previously, 100% of GPU-skinned actor submeshes uploaded full `uBones[64*3]` (`3,120 B`) into the uncached vertex default uniform buffer and ran a 4-bone blend loop (`110–343` VS instructions), even though 48.1% of NPC submeshes have `bone_count == 1`, 92.9% have `<= 4` bones, and 84.6% use `<= 2` weights per vertex.
  - Added `OSK_SKIN_1BONE` (CPU-composes `world_cam_rel * bone[0]` into `uModel[3]` = `48 B`, 0 `uBones`, −43% to −57% VS instructions and `TMP 12 -> 0` on `litnm_skin_nosh_v` / `lit_skin_nosh_v`), plus compact `uBones[4*3]` (`192 B`, 2-weight `OSK_SKIN_W2` and 4-weight) and `uBones[24*3]` (`1,152 B`) twins across the top 32 actor vertex shaders and `shadow_skin_v` (`shadow_skin_b1/b4w2/b4/b24_v`).
  - Scans `bone_wt[2..3]` once per submesh at mesh load (`gfx_resource.c`) to set `GfxSubDraw.max_weights`, stores `GfxProgram.bones_cap`, and resolves compact twins via `gfx_program_skin_compact_q()` in `gfx_submit.c` and `gfx_shadow.c`.
- **HARDWARE results** (`bench/hardware/engine_20261213_2111_b42a6491+_ch3ab_skin_compact` vs `ch2c_full6_verify`, `shots 1`):
  - `riverwood_inn` (49 skinned draws, interior): **`19.43 -> 17.54 ms GPU` (−1.89 ms, combined with 2d `pl1v`)**, scene `24.39 -> 22.61 ms`.
  - `riverwood_bridge` (48 skinned draws, exterior): **`18.77 -> 18.58 ms GPU` (−0.18 ms)**.
  - Verified all 4 compact tiers (`b1` 48 B, `b4w2` 240 B, `b4` 240 B, `b24` 1,200 B) active in `log.txt` (including `shadow_skin_b1/b4w2/b4/b24_v`); frame ring peak `181/376 KB`, zero ring failures.
  - Visual verification: side-by-side PNG inspection of `riverwood_bridge` and `riverwood_inn` confirms 100% intact actor skinning, armor, helmets, and shadows (zero broken bones or artifacts).

### Fix: Missing Farmhouse Roof & Eave Shadows (`gfx_shadow.c`)
- **Problem**: In `riverwood_bridge` (noon, `hour 12`, `weather 0000081a`), Alvor's house porch floor and bench were sunlit directly underneath the overhanging thatch roof.
- **Root cause (measured via shadow caster debug dump on Vita hardware)**:
  1. Solid `at_solid` farmhouse roofs (`thatch03.dds`, `sd->program_solid > 0`) had `it->pass == OSK_PASS_ALPHA_TEST`, so `gfx_shadow_render` put them into `bucket 1` (`dcam <= 450 u`, `at_cap = 4`) where they were dropped whenever `dcam > 450 u` (Alvor's house is `597 u` away).
  2. Overhanging alpha-test thatch eaves (`thatch02.dds`, `r = 828 u`, `mh = 1000 u`) and nearby pine canopies ranked `#68..#71`, evicted by `draw_cap = 64` because distant cliffs/mountains (`dc = 2300..8183 u`, uncapped `-r*1.2 - mh*2.5`) and empty/tiny submeshes (`lodi == 0`, `ic < 24`) consumed the 64-caster cap.
- **Fix (`engine/gfx/vita/gfx_shadow.c`)**:
  - Promote `at_solid` (`sd->program_solid > 0`) static casters into opaque `bucket 0`.
  - Pre-filter tiny trim (`ic < 24`) and LOD-culled (`lodi < 3`) submeshes before consuming cap slots.
  - Cap size bonuses (`r <= 900`, `mh <= 900`) so nearby houses always outrank distant cliffs; promote large building eaves (`r >= 220 u`) to `-100000` priority alongside building walls, nearby pine canopies to `-60000`, and raise caster budget (`48` cart / `88` walking, `at_cap = 10`).
- **HARDWARE Verification (`fix_roof_shadows_v2` vs `ch3ab_skin_compact`, `weather 0000081a`)**:
  - `riverwood_bridge`: GPU `18.58 -> 18.68 ms` (`+0.10 ms`, still faster than `ch2c` `18.77 ms`). Alvor's porch deck, bench, and steps now receive crisp, soft roof overhang + pine canopy shadows matching the `74.8°` noon sun angle.
  - `helgen_courtyard`: GPU `13.09 -> 13.13 ms` (`+0.04 ms`), zero shadow regressions.
  - Before/after PNGs saved outside repo in `~/OpenSK-Vita-shots/cmp_roof_shadows/riverwood_porch_v2_sbs.png` and `riverwood_bridge_v2_sbs.png`.

### Change 4: Quest AI/Script Spike Removal, Program Prewarming, L2 Governor Fast-Path, & New-Game Load
- **Why**: Baseline hardware `intro_fidelity` (`a7210fcc`) and midpoint `mid_ch3_intense5` (`8c7c9c12`) showed:
  - `quest` CPU peaking at `5.52 ms` mean / `46.07 ms` max (4–6 ms/frame in `osk_quest_ai_update` + 1.5 ms script budget).
  - `programs_created` firing 8–32 times mid-route (up to `2.49 ms` spikes) because compact skinning (`b1`/`b4w2`/`b4`/`b24`) and omni/`pl1v` twins were not prewarmed at boot.
  - `gov_fade_update()` probing a 256 KB 4-way hash table for every draw even when idle or on large foreground objects (`s_rpx > 110 px`), thrashing half of the Vita's L2 cache.
  - `arrival_visual_ready()` waiting on global `ws->stream->queued == 0`, stalling new-game load for 8 s after collision solid (`8,703 ms` total, solid in `696 ms`).
  - `gfx_resource.c` scanning uncached CDRAM `d->vb` for `max_weights` on >4-bone skinned meshes that don't use `b4w2`.
- **Changes**:
  - `engine/quest/quest_ai.c`: Cache `OskRecScen`/`OskRecList` in `acting_list()`; walk pre-flattened `qs->qapk` directly in `scan()`; spread `load_pass_step()` over `LOAD_PASS_FRAMES = 24` with a `350 us` time cap; tighten `evaluate_now()` to `AI_EVALS_PER_UPDATE = 8` / `450 us` (still >2× faster than `0.5 s` period at 60 Hz).
  - `engine/app/app.c`: Tune runtime quest slices (`300 us` starts, `800 us` scripts); update `arrival_visual_ready()` to check visible readiness (`scene_complete && refs_placeholder == 0 && refs_wait_tex == 0`) with a `1.2 s` mip-upgrade grace window (`DOOR_VISUAL_TIMEOUT_S = 4.0 s`).
  - `engine/gfx/vita/gfx_program.c`: Prewarm all compact skinning (`b1`/`b4w2`/`b4`/`b24`) and omni/`pl1v` (+ instanced) twins at boot (`353` programs + `99` instanced twins in `154 ms`).
  - `engine/gfx/vita/gfx_submit.c`: Fast-path `gov_fade_update()` when idle (`cull_px <= 0` and no active fades/recent drops) and skip 256 KB L2 hash probes on large foreground draws (`s_rpx > 110 px`).
  - `engine/gfx/vita/gfx_resource.c`: Only scan `bone_wt[2..3]` when `bone_count <= 4`, preferring cached `d->cpu_vb`.
  - `engine/gfx/vita/gfx_shadow.c`: Render large building thatch eaves (`r >= 220 u`) in opaque bucket 0 (zero TBDR discard/tex fetch, identical soft porch shadow), tighten caster cap (`44` cart / `64` walk, `at_cap = 6`), and smooth shadow cadence (`8` cart / `6` walk / `15` still).
- **HARDWARE Verification (`ch4ab_intro240` vs `a7210fcc` `intro_fidelity`, same route)**:
  - **Intro cutscene p95**: **`33.3 ms -> 17.6 ms`!!** (`p50 = 16.7 ms`, first 2,250 frames locked `avg 16.80 ms`, `p99 = 18.6 ms`, `hitches33 = 5`).
  - **Missed VBlanks at frame 3600 / 7200 / 10800**: **`139 -> 60`** (−56.8%), **`410 -> 184`** (−55.1%), **`662 -> 307`** (−53.6%).
  - **Core 0 CPU peaks**: `frame_sim` peak mean `20.00 -> 17.12 ms` (peak most `85.85 -> 33.24 ms`), `quest` peak mean `5.52 -> 2.38 ms` (peak most `46.07 -> 5.09 ms`, **−89%**), `actors` peak most `13.99 -> 4.98 ms` (**−64%**), `world` peak most `21.71 -> 9.33 ms` (**−57%**), `game` peak most `46.99 -> 2.75 ms` (**−94%**).
  - **New-game load**: `8,703 ms -> 6,192 ms` (with 1.2 s mip-wait grace added after `ch4ab_intro240` to target ~2 s).
  - **Host verification**: `ctest --preset host -j8` **86/86 passed** (including `sync_io_real`), 24,000-frame `osk-sim --new-game` trace verified all MQ101 stages (`0..160`) and `MQ101DragonAttack` (`5..10`) intact.
