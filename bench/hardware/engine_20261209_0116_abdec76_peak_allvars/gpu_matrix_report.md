# GPU attribution matrix

Label: **HARDWARE**; build abdec76; 74 rows.

Samples per row 16, warm-up 6 frames, passes 2, run time 113.1 s.

GPU time = sampled frame, sceGxmEndScene -> fragment done, median per row, then median over passes (`clean` timing: vblank 0, display queue drained, GPU idle at scene start). Scene = sceGxmBeginScene -> done (includes vertex work overlapped with CPU submission). Spread = max - min over passes.


## approach_peak

Pose [14931, -48534, 895] yaw 62.0 pitch -5.0 hour 12.0, settled at frame 257. GPU memory: CDRAM 63448/81920 KB, main 8312/32768 KB; textures 452 (no mips 0, in main 0), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 36.30 | 0.03 | 0.00 | 100 | 50.18 | 13.70 | 2154 | 656302 | 52 | 719 | 0 | 0 |
| baseline_run1 | 36.41 | 0.03 | 0.11 | 100 | 50.31 | 13.80 | 2154 | 656302 | 52 | 719 | 0 | 0 |
| clear_only | 4.39 | 0.12 | -31.90 | 12 | 11.03 | 6.44 | 0 | 0 | 2 | 0 | 2154 | 0 |
| flat_frag | 26.48 | 0.33 | -9.81 | 73 | 39.19 | 12.54 | 2154 | 656302 | 47 | 0 | 0 | 0 |
| half_res_viewport | 29.45 | 0.12 | -6.85 | 81 | 43.57 | 13.95 | 2154 | 656302 | 52 | 719 | 0 | 0 |
| flat_half_res | 24.68 | 0.09 | -11.62 | 68 | 37.42 | 12.56 | 2154 | 656302 | 47 | 0 | 0 | 0 |
| no_discard | 30.08 | 0.02 | -6.22 | 83 | 44.01 | 13.79 | 2154 | 656302 | 52 | 719 | 0 | 0 |
| unlit_frag | 31.14 | 0.14 | -5.16 | 86 | 44.53 | 13.27 | 2154 | 656302 | 52 | 266 | 0 | 0 |
| no_normalmap | 32.56 | 0.01 | -3.73 | 90 | 46.34 | 13.53 | 2154 | 656302 | 51 | 611 | 0 | 0 |
| no_specular | 35.22 | 0.05 | -1.08 | 97 | 49.15 | 13.70 | 2154 | 656302 | 51 | 719 | 0 | 0 |
| terrain_1layer | 35.00 | 0.11 | -1.30 | 96 | 48.77 | 13.57 | 2154 | 656302 | 52 | 390 | 0 | 0 |
| terrain_off | 33.71 | 0.16 | -2.58 | 93 | 46.84 | 12.89 | 1927 | 540078 | 51 | 370 | 227 | 0 |
| statics_off | 18.71 | 0.06 | -17.59 | 52 | 27.33 | 8.40 | 492 | 375402 | 37 | 521 | 1662 | 0 |
| occlusion_off | 36.30 | 0.04 | 0.01 | 100 | 50.12 | 13.67 | 2154 | 656302 | 52 | 719 | 0 | 0 |
| actors_off | 34.71 | 0.01 | -1.58 | 96 | 48.48 | 13.54 | 2057 | 606734 | 43 | 648 | 97 | 0 |
| lod_off | 32.39 | 0.23 | -3.91 | 89 | 46.32 | 13.78 | 2115 | 468666 | 51 | 687 | 39 | 0 |
| treelod_off | 35.81 | 0.03 | -0.49 | 99 | 49.71 | 13.82 | 2106 | 652626 | 51 | 718 | 48 | 0 |
| grass_off | 36.27 | 0.07 | -0.03 | 100 | 50.38 | 13.87 | 2153 | 656248 | 51 | 718 | 1 | 0 |
| water_off | 35.85 | 0.14 | -0.45 | 99 | 49.82 | 13.86 | 2135 | 654530 | 50 | 718 | 19 | 0 |
| sky_off | 35.91 | 0.04 | -0.39 | 99 | 49.97 | 13.94 | 2153 | 654958 | 51 | 717 | 1 | 0 |
| blended_off | 35.75 | 0.05 | -0.55 | 98 | 49.34 | 13.54 | 2062 | 634779 | 18 | 595 | 92 | 0 |
| discard_off | 21.72 | 0.03 | -14.57 | 60 | 33.27 | 11.35 | 1359 | 517083 | 44 | 668 | 795 | 0 |
| tex_tiny | 35.02 | 0.29 | -1.27 | 96 | 49.05 | 13.79 | 2154 | 656302 | 52 | 5 | 0 | 0 |
| tex_lod_bias | 35.69 | 0.04 | -0.60 | 98 | 49.75 | 13.97 | 2154 | 656302 | 52 | 719 | 0 | 0 |
| depth_store | 36.61 | 0.14 | 0.31 | 101 | 50.70 | 13.91 | 2154 | 656302 | 52 | 719 | 0 | 32640 |
| no_point_lights | 36.25 | 0.02 | -0.05 | 100 | 50.28 | 13.89 | 2154 | 656302 | 52 | 719 | 0 | 0 |
| no_point_lights_unlit | 30.94 | 0.35 | -5.36 | 85 | 44.33 | 13.24 | 2154 | 656302 | 52 | 266 | 0 | 0 |
| flat_no_blend | 26.13 | 0.09 | -10.17 | 72 | 38.70 | 12.31 | 2062 | 634779 | 18 | 0 | 92 | 0 |
| pl_framewide | 36.33 | 0.03 | 0.03 | 100 | 50.41 | 13.90 | 2154 | 656302 | 52 | 719 | 0 | 0 |
| terrain_rowmajor | 37.60 | 0.71 | 1.31 | 104 | 51.67 | 13.90 | 2154 | 656302 | 52 | 719 | 0 | 0 |
| mesh_lod_off | 49.14 | 0.24 | 12.85 | 135 | 60.66 | 11.32 | 2157 | 958470 | 52 | 719 | 0 | 32640 |
| vs_legacy | 38.66 | 0.09 | 2.37 | 107 | 50.26 | 11.45 | 2154 | 656302 | 52 | 719 | 0 | 0 |
| draw_dup | 33.00 | 3.71 | -3.30 | 91 | 55.07 | 20.78 | 4308 | 656302 | 52 | 719 | 0 | 0 |
| draw_split | 33.56 | 0.09 | -2.74 | 92 | 55.94 | 21.01 | 4304 | 656302 | 52 | 719 | 0 | 0 |
| draw_cpu_pad | 36.23 | 0.09 | -0.07 | 100 | 53.02 | 16.66 | 2154 | 656302 | 52 | 719 | 0 | 0 |
| lodblk_lod_off | 36.34 | 0.01 | 0.05 | 100 | 50.30 | 13.87 | 2154 | 656302 | 52 | 719 | 0 | 0 |
| baseline_end | 36.30 | 0.00 | 0.00 | 100 | 50.08 | 13.67 | 2154 | 656302 | 52 | 719 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 4.39 ms (12%)
- fragment shading (baseline - flat_frag): 9.81 ms (27%); vertex + raster + HSR floor 26.48 ms
- pixel-proportional work from the 1/4-area viewport: 9.13 ms (25%), rest 27.17 ms
- vertex-bound floor (flat_half_res - clear_only): 20.28 ms
- terrain: +2.58 ms (+7%) [terrain_off]
- full-detail statics: +17.59 ms (+48%) [statics_off]
- actors: +1.58 ms (+4%) [actors_off]
- object LOD: +3.91 ms (+11%) [lod_off]
- tree LOD cards: +0.49 ms (+1%) [treelod_off]
- grass: +0.03 ms (+0%) [grass_off]
- water: +0.45 ms (+1%) [water_off]
- sky + clouds: +0.39 ms (+1%) [sky_off]
- blended (effects): +0.55 ms (+2%) [blended_off]
- all alpha-tested draws: +14.57 ms (+40%) [discard_off]
- discard instruction (vs opaque): +6.22 ms (+17%) [no_discard]
- lighting/fog/grade in lit fragment programs: +5.16 ms (+14%) [unlit_frag]
- normal mapping: +3.73 ms (+10%) [no_normalmap]
- specular: +1.08 ms (+3%) [no_specular]
- terrain layers 2-5: +1.30 ms (+4%) [terrain_1layer]
- texture fetch bandwidth: +1.27 ms (+4%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.60 ms (+2%) [tex_lod_bias]
- point lights (T-P3): +0.05 ms (+0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +5.36 ms (+15%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +10.17 ms (+28%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.03 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +1.31 ms saved (+4%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +12.85 ms saved (+35%) [mesh_lod_off]
- T-V3 per-draw block static vertex programs (legacy minus T-V3): +2.37 ms saved (+7%) [vs_legacy]
- T-D1 LOD-block levels (full-detail blocks minus levels): +0.05 ms saved (+0%) [lodblk_lod_off]
- T-D1 fixed per-draw cost (same state, degenerate triangle): -3298 us for 2154 extra draws = -1.53 us/draw -> -3.30 ms (-9%) of this pose's 2154 draws [draw_dup]
- T-D1 per-draw cost incl. per-tile state (draw split in two; + shared vertices): -2740 us for 2150 extra draws = -1.27 us/draw -> -2.75 ms (-8%) of this pose's 2154 draws [draw_split]
- T-D1 control (draw_dup's CPU block build, no draw): -0.07 ms (~0 = GPU time does not depend on CPU submit time; else read dup/split against it) [draw_cpu_pad]
- run-1 timing method vs clean: 36.41 vs 36.30 ms (+0.11 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.00 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## Summary

| pose | baseline ms | floor ms | fragment ms | pixel-proportional ms |
|---|---:|---:|---:|---:|
| approach_peak | 36.30 | 4.39 | 9.81 | 9.13 |
