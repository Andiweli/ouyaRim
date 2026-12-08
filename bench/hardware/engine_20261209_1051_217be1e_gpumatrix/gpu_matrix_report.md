# GPU attribution matrix

Label: **HARDWARE**; build 217be1e; 400 rows.

Samples per row 16, warm-up 6 frames, passes 2, run time 343.2 s.

GPU time = sampled frame, sceGxmEndScene -> fragment done, median per row, then median over passes (`clean` timing: vblank 0, display queue drained, GPU idle at scene start). Scene = sceGxmBeginScene -> done (includes vertex work overlapped with CPU submission). Spread = max - min over passes.


## riverwood_bridge

Pose [21600, -45600, -3] yaw 20.0 pitch 0.0 hour 12.0, settled at frame 347. GPU memory: CDRAM 81682/81920 KB, main 11117/32768 KB; textures 558 (no mips 0, in main 59), meshes in main 29.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 27.53 | 0.33 | 0.00 | 100 | 34.95 | 7.23 | 832 | 538619 | 177 | 661 | 0 | 0 |
| baseline_run1 | 27.54 | 0.36 | 0.01 | 100 | 35.06 | 7.34 | 832 | 538619 | 177 | 661 | 0 | 0 |
| clear_only | 1.05 | 0.00 | -26.48 | 4 | 4.78 | 3.55 | 0 | 0 | 2 | 0 | 1183 | 0 |
| flat_frag | 18.03 | 0.34 | -9.50 | 65 | 24.87 | 6.65 | 1183 | 538619 | 36 | 0 | 0 | 0 |
| half_res_viewport | 21.19 | 0.22 | -6.34 | 77 | 28.79 | 7.41 | 832 | 538619 | 177 | 661 | 0 | 0 |
| flat_half_res | 16.37 | 0.47 | -11.16 | 59 | 23.22 | 6.65 | 1183 | 538619 | 36 | 0 | 0 | 0 |
| no_discard | 20.86 | 0.47 | -6.67 | 76 | 28.61 | 7.52 | 1007 | 538619 | 112 | 661 | 0 | 0 |
| unlit_frag | 21.78 | 0.33 | -5.75 | 79 | 29.22 | 7.22 | 1183 | 538619 | 39 | 211 | 0 | 0 |
| no_normalmap | 22.90 | 0.22 | -4.63 | 83 | 30.52 | 7.43 | 1008 | 538619 | 103 | 589 | 0 | 0 |
| no_specular | 26.62 | 0.32 | -0.91 | 97 | 34.30 | 7.45 | 895 | 538619 | 141 | 661 | 0 | 0 |
| terrain_1layer | 27.19 | 0.31 | -0.34 | 99 | 34.62 | 7.23 | 832 | 538619 | 177 | 304 | 0 | 0 |
| terrain_off | 25.56 | 0.42 | -1.97 | 93 | 32.36 | 6.60 | 634 | 437243 | 176 | 284 | 198 | 0 |
| statics_off | 18.04 | 0.01 | -9.49 | 66 | 23.35 | 5.10 | 377 | 350664 | 24 | 507 | 806 | 0 |
| occlusion_off | 27.52 | 0.30 | -0.01 | 100 | 34.95 | 7.22 | 832 | 538619 | 177 | 661 | 0 | 0 |
| actors_off | 26.00 | 0.45 | -1.52 | 94 | 33.35 | 7.19 | 787 | 509788 | 169 | 621 | 45 | 0 |
| lod_off | 22.92 | 0.37 | -4.61 | 83 | 30.38 | 7.28 | 789 | 339737 | 176 | 625 | 43 | 0 |
| treelod_off | 27.27 | 0.32 | -0.25 | 99 | 34.94 | 7.45 | 809 | 535801 | 176 | 660 | 23 | 0 |
| grass_off | 27.56 | 0.32 | 0.03 | 100 | 35.16 | 7.43 | 832 | 538619 | 177 | 661 | 0 | 0 |
| water_off | 27.37 | 0.39 | -0.16 | 99 | 34.95 | 7.38 | 811 | 532921 | 176 | 660 | 21 | 0 |
| sky_off | 26.96 | 0.38 | -0.57 | 98 | 34.60 | 7.43 | 831 | 537275 | 176 | 659 | 1 | 0 |
| blended_off | 26.40 | 0.43 | -1.13 | 96 | 33.76 | 7.15 | 768 | 522797 | 156 | 574 | 64 | 0 |
| discard_off | 19.00 | 0.23 | -8.53 | 69 | 25.58 | 6.38 | 611 | 443957 | 106 | 617 | 396 | 0 |
| tex_tiny | 26.63 | 0.30 | -0.89 | 97 | 34.09 | 7.26 | 832 | 538619 | 177 | 5 | 0 | 0 |
| tex_lod_bias | 27.27 | 0.32 | -0.26 | 99 | 34.94 | 7.45 | 832 | 538619 | 177 | 661 | 0 | 0 |
| depth_store | 27.77 | 0.38 | 0.24 | 101 | 35.38 | 7.43 | 832 | 538619 | 177 | 661 | 0 | 32640 |
| no_point_lights | 25.70 | 0.33 | -1.82 | 93 | 32.93 | 7.01 | 832 | 538619 | 174 | 651 | 0 | 0 |
| no_point_lights_unlit | 21.07 | 0.29 | -6.46 | 77 | 28.02 | 6.74 | 1183 | 538619 | 36 | 205 | 0 | 0 |
| flat_no_blend | 17.38 | 0.37 | -10.15 | 63 | 24.03 | 6.47 | 1119 | 522797 | 18 | 0 | 64 | 0 |
| pl_framewide | 34.05 | 0.59 | 6.52 | 124 | 40.90 | 6.65 | 1183 | 538619 | 35 | 647 | 0 | 0 |
| terrain_rowmajor | 28.03 | 0.30 | 0.50 | 102 | 35.66 | 7.44 | 832 | 538619 | 177 | 661 | 0 | 0 |
| mesh_lod_off | 31.30 | 0.00 | 3.77 | 114 | 38.24 | 6.74 | 874 | 657742 | 150 | 661 | 0 | 0 |
| vs_legacy | 29.08 | 0.38 | 1.55 | 106 | 36.26 | 6.99 | 1183 | 538619 | 39 | 661 | 0 | 0 |
| draw_dup | 28.35 | 0.55 | 0.82 | 103 | 37.51 | 8.99 | 2366 | 538619 | 39 | 661 | 0 | 0 |
| draw_split | 28.40 | 0.20 | 0.87 | 103 | 37.67 | 9.09 | 2364 | 538619 | 39 | 661 | 0 | 0 |
| draw_cpu_pad | 27.65 | 0.39 | 0.12 | 100 | 36.43 | 8.58 | 1183 | 538619 | 39 | 661 | 0 | 0 |
| lodblk_lod_off | 27.53 | 0.38 | -0.00 | 100 | 35.15 | 7.42 | 832 | 538619 | 177 | 661 | 0 | 0 |
| governor | 27.03 | 0.05 | -0.50 | 98 | 34.43 | 7.22 | 764 | 501170 | 155 | 653 | 0 | 0 |
| v3b_off | 27.51 | 0.04 | -0.01 | 100 | 36.57 | 8.86 | 1183 | 523116 | 39 | 661 | 0 | 0 |
| inst_off | 27.49 | 0.01 | -0.04 | 100 | 35.10 | 7.43 | 1183 | 523116 | 39 | 661 | 0 | 0 |
| baseline_end | 27.37 | 0.06 | -0.15 | 99 | 34.91 | 7.31 | 828 | 523116 | 175 | 661 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (4%)
- fragment shading (baseline - flat_frag): 9.50 ms (35%); vertex + raster + HSR floor 18.03 ms
- pixel-proportional work from the 1/4-area viewport: 8.46 ms (31%), rest 19.07 ms
- vertex-bound floor (flat_half_res - clear_only): 15.32 ms
- terrain: +1.97 ms (+7%) [terrain_off]
- full-detail statics: +9.49 ms (+34%) [statics_off]
- actors: +1.52 ms (+6%) [actors_off]
- object LOD: +4.61 ms (+17%) [lod_off]
- tree LOD cards: +0.25 ms (+1%) [treelod_off]
- grass: -0.03 ms (-0%) [grass_off]
- water: +0.16 ms (+1%) [water_off]
- sky + clouds: +0.57 ms (+2%) [sky_off]
- blended (effects): +1.13 ms (+4%) [blended_off]
- all alpha-tested draws: +8.53 ms (+31%) [discard_off]
- discard instruction (vs opaque): +6.67 ms (+24%) [no_discard]
- lighting/fog/grade in lit fragment programs: +5.75 ms (+21%) [unlit_frag]
- normal mapping: +4.63 ms (+17%) [no_normalmap]
- specular: +0.91 ms (+3%) [no_specular]
- terrain layers 2-5: +0.34 ms (+1%) [terrain_1layer]
- texture fetch bandwidth: +0.89 ms (+3%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.26 ms (+1%) [tex_lod_bias]
- point lights (T-P3): +1.82 ms (+7%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +6.46 ms (+23%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +10.15 ms (+37%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +6.52 ms saved (+24%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.50 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +3.77 ms saved (+14%) [mesh_lod_off]
- T-V3 per-draw block static vertex programs (legacy minus T-V3): +1.55 ms saved (+6%) [vs_legacy]
- T-D1 LOD-block levels (full-detail blocks minus levels): -0.00 ms saved (-0%) [lodblk_lod_off]
- T-D1 fixed per-draw cost (same state, degenerate triangle): +820 us for 1534 extra draws = 0.53 us/draw -> 0.44 ms (2%) of this pose's 832 draws [draw_dup]
- T-D1 per-draw cost incl. per-tile state (draw split in two; + shared vertices): +874 us for 1532 extra draws = 0.57 us/draw -> 0.47 ms (2%) of this pose's 832 draws [draw_split]
- T-D1 control (draw_dup's CPU block build, no draw): +0.12 ms (~0 = GPU time does not depend on CPU submit time; else read dup/split against it) [draw_cpu_pad]
- run-1 timing method vs clean: 27.54 vs 27.53 ms (+0.01 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.15 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## whiterun_vista

Pose [24500, -30500, 1600] yaw -15.0 pitch -6.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 81595/81920 KB, main 19209/32768 KB; textures 612 (no mips 0, in main 80), meshes in main 75.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 22.58 | 0.07 | 0.00 | 100 | 26.70 | 3.93 | 536 | 446926 | 59 | 499 | 0 | 0 |
| baseline_run1 | 29.33 | 0.05 | 6.75 | 130 | 33.37 | 3.87 | 536 | 446926 | 59 | 499 | 0 | 0 |
| clear_only | 1.05 | 0.00 | -21.52 | 5 | 3.07 | 1.84 | 0 | 0 | 2 | 0 | 687 | 0 |
| flat_frag | 13.89 | 0.03 | -8.69 | 62 | 17.58 | 3.52 | 687 | 446926 | 21 | 0 | 0 | 0 |
| half_res_viewport | 18.77 | 0.02 | -3.80 | 83 | 23.04 | 4.06 | 536 | 446926 | 59 | 499 | 0 | 0 |
| flat_half_res | 13.62 | 0.01 | -8.96 | 60 | 17.33 | 3.54 | 687 | 446926 | 21 | 0 | 0 | 0 |
| no_discard | 17.33 | 0.02 | -5.25 | 77 | 21.56 | 4.06 | 583 | 446926 | 44 | 499 | 0 | 0 |
| unlit_frag | 18.67 | 0.01 | -3.91 | 83 | 22.67 | 3.82 | 687 | 446926 | 21 | 89 | 0 | 0 |
| no_normalmap | 22.01 | 0.04 | -0.57 | 97 | 26.34 | 4.17 | 640 | 446926 | 35 | 473 | 0 | 0 |
| no_specular | 22.51 | 0.04 | -0.07 | 100 | 26.73 | 4.04 | 536 | 446926 | 58 | 499 | 0 | 0 |
| terrain_1layer | 20.93 | 0.01 | -1.64 | 93 | 24.86 | 3.74 | 536 | 446926 | 59 | 134 | 0 | 0 |
| terrain_off | 17.19 | 0.02 | -5.38 | 76 | 20.59 | 3.20 | 326 | 339406 | 58 | 119 | 210 | 0 |
| statics_off | 15.88 | 0.03 | -6.70 | 70 | 19.18 | 3.13 | 319 | 317595 | 17 | 446 | 368 | 0 |
| occlusion_off | 22.57 | 0.03 | -0.01 | 100 | 26.69 | 3.92 | 536 | 446926 | 59 | 499 | 0 | 0 |
| actors_off | 21.94 | 0.12 | -0.63 | 97 | 26.06 | 3.92 | 513 | 431823 | 52 | 476 | 23 | 0 |
| lod_off | 18.97 | 0.01 | -3.60 | 84 | 23.05 | 3.91 | 503 | 262928 | 58 | 465 | 33 | 0 |
| treelod_off | 21.73 | 0.04 | -0.85 | 96 | 25.89 | 3.96 | 503 | 443722 | 58 | 498 | 33 | 0 |
| grass_off | 22.52 | 0.01 | -0.06 | 100 | 26.75 | 4.04 | 531 | 446536 | 58 | 497 | 5 | 0 |
| water_off | 22.51 | 0.06 | -0.07 | 100 | 26.66 | 4.01 | 524 | 441086 | 58 | 498 | 12 | 0 |
| sky_off | 20.76 | 0.02 | -1.82 | 92 | 24.97 | 4.04 | 535 | 445582 | 58 | 497 | 1 | 0 |
| blended_off | 22.46 | 0.05 | -0.12 | 99 | 26.66 | 4.00 | 527 | 445469 | 54 | 486 | 9 | 0 |
| discard_off | 16.12 | 0.03 | -6.45 | 71 | 19.93 | 3.64 | 392 | 385506 | 39 | 476 | 191 | 0 |
| tex_tiny | 21.81 | 0.07 | -0.76 | 97 | 25.89 | 3.93 | 536 | 446926 | 59 | 5 | 0 | 0 |
| tex_lod_bias | 22.20 | 0.07 | -0.38 | 98 | 26.45 | 4.06 | 536 | 446926 | 59 | 499 | 0 | 0 |
| depth_store | 22.81 | 0.02 | 0.24 | 101 | 27.08 | 4.09 | 536 | 446926 | 59 | 499 | 0 | 32640 |
| no_point_lights | 22.54 | 0.01 | -0.04 | 100 | 26.74 | 4.03 | 536 | 446926 | 59 | 499 | 0 | 0 |
| no_point_lights_unlit | 18.66 | 0.07 | -3.92 | 83 | 22.68 | 3.82 | 687 | 446926 | 21 | 89 | 0 | 0 |
| flat_no_blend | 13.76 | 0.00 | -8.81 | 61 | 17.46 | 3.51 | 678 | 445469 | 16 | 0 | 9 | 0 |
| pl_framewide | 22.53 | 0.05 | -0.05 | 100 | 26.80 | 4.06 | 536 | 446926 | 59 | 499 | 0 | 0 |
| terrain_rowmajor | 23.05 | 0.12 | 0.48 | 102 | 27.29 | 4.06 | 536 | 446926 | 59 | 499 | 0 | 0 |
| mesh_lod_off | 23.54 | 0.01 | 0.96 | 104 | 27.41 | 3.68 | 543 | 500550 | 45 | 499 | 0 | 0 |
| vs_legacy | 23.54 | 0.03 | 0.96 | 104 | 27.55 | 3.84 | 687 | 446926 | 21 | 499 | 0 | 0 |
| draw_dup | 23.14 | 0.01 | 0.57 | 103 | 28.15 | 4.82 | 1374 | 446926 | 21 | 499 | 0 | 0 |
| draw_split | 23.31 | 0.01 | 0.73 | 103 | 28.34 | 4.84 | 1374 | 446926 | 21 | 499 | 0 | 0 |
| draw_cpu_pad | 22.48 | 0.03 | -0.09 | 100 | 27.30 | 4.62 | 687 | 446926 | 21 | 499 | 0 | 0 |
| lodblk_lod_off | 22.55 | 0.03 | -0.02 | 100 | 26.79 | 4.04 | 536 | 446926 | 59 | 499 | 0 | 0 |
| governor | 22.54 | 0.03 | -0.04 | 100 | 26.86 | 4.13 | 536 | 446926 | 59 | 499 | 0 | 0 |
| v3b_off | 22.52 | 0.05 | -0.05 | 100 | 27.48 | 4.78 | 687 | 446926 | 21 | 499 | 0 | 0 |
| inst_off | 22.49 | 0.05 | -0.08 | 100 | 26.78 | 4.08 | 687 | 446926 | 21 | 499 | 0 | 0 |
| baseline_end | 22.54 | 0.05 | -0.04 | 100 | 26.70 | 3.96 | 536 | 446926 | 59 | 499 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (5%)
- fragment shading (baseline - flat_frag): 8.69 ms (38%); vertex + raster + HSR floor 13.89 ms
- pixel-proportional work from the 1/4-area viewport: 5.07 ms (22%), rest 17.50 ms
- vertex-bound floor (flat_half_res - clear_only): 12.57 ms
- terrain: +5.38 ms (+24%) [terrain_off]
- full-detail statics: +6.70 ms (+30%) [statics_off]
- actors: +0.63 ms (+3%) [actors_off]
- object LOD: +3.60 ms (+16%) [lod_off]
- tree LOD cards: +0.85 ms (+4%) [treelod_off]
- grass: +0.06 ms (+0%) [grass_off]
- water: +0.07 ms (+0%) [water_off]
- sky + clouds: +1.82 ms (+8%) [sky_off]
- blended (effects): +0.12 ms (+1%) [blended_off]
- all alpha-tested draws: +6.45 ms (+29%) [discard_off]
- discard instruction (vs opaque): +5.25 ms (+23%) [no_discard]
- lighting/fog/grade in lit fragment programs: +3.91 ms (+17%) [unlit_frag]
- normal mapping: +0.57 ms (+3%) [no_normalmap]
- specular: +0.07 ms (+0%) [no_specular]
- terrain layers 2-5: +1.64 ms (+7%) [terrain_1layer]
- texture fetch bandwidth: +0.76 ms (+3%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.38 ms (+2%) [tex_lod_bias]
- point lights (T-P3): +0.04 ms (+0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +3.92 ms (+17%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +8.81 ms (+39%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): -0.05 ms saved (-0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.48 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +0.96 ms saved (+4%) [mesh_lod_off]
- T-V3 per-draw block static vertex programs (legacy minus T-V3): +0.96 ms saved (+4%) [vs_legacy]
- T-D1 LOD-block levels (full-detail blocks minus levels): -0.02 ms saved (-0%) [lodblk_lod_off]
- T-D1 fixed per-draw cost (same state, degenerate triangle): +568 us for 838 extra draws = 0.68 us/draw -> 0.36 ms (2%) of this pose's 536 draws [draw_dup]
- T-D1 per-draw cost incl. per-tile state (draw split in two; + shared vertices): +730 us for 838 extra draws = 0.87 us/draw -> 0.47 ms (2%) of this pose's 536 draws [draw_split]
- T-D1 control (draw_dup's CPU block build, no draw): -0.09 ms (~0 = GPU time does not depend on CPU submit time; else read dup/split against it) [draw_cpu_pad]
- run-1 timing method vs clean: 29.33 vs 22.58 ms (+6.75 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.04 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## meadow_grass

Pose [14336, -22528, -3280] yaw 0.0 pitch -8.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 80143/81920 KB, main 26227/32768 KB; textures 691 (no mips 0, in main 93), meshes in main 89.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 22.36 | 0.02 | 0.00 | 100 | 28.14 | 5.59 | 576 | 402565 | 166 | 436 | 0 | 0 |
| baseline_run1 | 27.53 | 0.06 | 5.17 | 123 | 33.39 | 5.65 | 576 | 402565 | 166 | 436 | 0 | 0 |
| clear_only | 1.05 | 0.01 | -21.31 | 5 | 4.04 | 2.81 | 0 | 0 | 2 | 0 | 1084 | 0 |
| flat_frag | 13.79 | 0.01 | -8.57 | 62 | 19.49 | 5.51 | 1084 | 402565 | 23 | 0 | 0 | 0 |
| half_res_viewport | 16.74 | 0.04 | -5.62 | 75 | 22.79 | 5.85 | 576 | 402565 | 166 | 436 | 0 | 0 |
| flat_half_res | 12.78 | 0.04 | -9.58 | 57 | 18.55 | 5.61 | 1084 | 402565 | 23 | 0 | 0 | 0 |
| no_discard | 16.87 | 0.01 | -5.49 | 75 | 23.01 | 5.95 | 758 | 402565 | 119 | 436 | 0 | 0 |
| unlit_frag | 18.03 | 0.06 | -4.33 | 81 | 24.25 | 6.00 | 1084 | 402565 | 25 | 150 | 0 | 0 |
| no_normalmap | 21.40 | 0.01 | -0.96 | 96 | 27.64 | 6.02 | 902 | 402565 | 71 | 375 | 0 | 0 |
| no_specular | 22.23 | 0.04 | -0.13 | 99 | 28.43 | 6.02 | 798 | 402565 | 114 | 436 | 0 | 0 |
| terrain_1layer | 20.11 | 0.06 | -2.25 | 90 | 25.90 | 5.62 | 576 | 402565 | 166 | 230 | 0 | 0 |
| terrain_off | 19.47 | 0.01 | -2.89 | 87 | 25.00 | 5.30 | 455 | 340613 | 165 | 216 | 121 | 0 |
| statics_off | 15.75 | 0.03 | -6.61 | 70 | 19.74 | 3.83 | 236 | 295889 | 21 | 292 | 848 | 0 |
| occlusion_off | 22.50 | 0.00 | 0.14 | 101 | 28.31 | 5.62 | 576 | 402565 | 166 | 436 | 0 | 0 |
| actors_off | 21.61 | 0.03 | -0.75 | 97 | 27.51 | 5.67 | 551 | 383232 | 159 | 412 | 25 | 0 |
| lod_off | 17.81 | 0.05 | -4.55 | 80 | 23.62 | 5.62 | 543 | 203750 | 165 | 402 | 33 | 0 |
| treelod_off | 21.78 | 0.01 | -0.58 | 97 | 27.73 | 5.72 | 551 | 398847 | 165 | 435 | 25 | 0 |
| grass_off | 20.89 | 0.00 | -1.47 | 93 | 26.82 | 5.73 | 564 | 394179 | 165 | 433 | 12 | 0 |
| water_off | 22.32 | 0.03 | -0.04 | 100 | 28.23 | 5.74 | 562 | 400941 | 163 | 435 | 14 | 0 |
| sky_off | 21.23 | 0.08 | -1.13 | 95 | 27.27 | 5.86 | 575 | 401221 | 165 | 434 | 1 | 0 |
| blended_off | 22.23 | 0.02 | -0.13 | 99 | 28.12 | 5.71 | 564 | 400587 | 159 | 419 | 12 | 0 |
| discard_off | 15.78 | 0.01 | -6.58 | 71 | 21.03 | 5.07 | 434 | 349309 | 114 | 390 | 324 | 0 |
| tex_tiny | 21.16 | 0.08 | -1.20 | 95 | 27.02 | 5.67 | 576 | 402565 | 166 | 5 | 0 | 0 |
| tex_lod_bias | 21.76 | 0.03 | -0.60 | 97 | 27.72 | 5.80 | 576 | 402565 | 166 | 436 | 0 | 0 |
| depth_store | 22.63 | 0.07 | 0.27 | 101 | 28.61 | 5.77 | 576 | 402565 | 166 | 436 | 0 | 32640 |
| no_point_lights | 22.41 | 0.03 | 0.05 | 100 | 28.44 | 5.82 | 576 | 402565 | 166 | 436 | 0 | 0 |
| no_point_lights_unlit | 18.09 | 0.04 | -4.27 | 81 | 24.26 | 6.00 | 1084 | 402565 | 25 | 150 | 0 | 0 |
| flat_no_blend | 13.70 | 0.05 | -8.66 | 61 | 19.34 | 5.46 | 1072 | 400587 | 18 | 0 | 12 | 0 |
| pl_framewide | 22.45 | 0.03 | 0.09 | 100 | 28.40 | 5.75 | 576 | 402565 | 166 | 436 | 0 | 0 |
| terrain_rowmajor | 22.68 | 0.13 | 0.32 | 101 | 28.66 | 5.79 | 576 | 402565 | 166 | 436 | 0 | 0 |
| mesh_lod_off | 24.86 | 0.04 | 2.50 | 111 | 30.24 | 5.15 | 638 | 533256 | 133 | 437 | 0 | 0 |
| vs_legacy | 23.83 | 0.04 | 1.47 | 107 | 29.76 | 5.74 | 1084 | 402565 | 25 | 436 | 0 | 0 |
| draw_dup | 23.85 | 0.06 | 1.49 | 107 | 31.55 | 7.53 | 2168 | 402565 | 25 | 436 | 0 | 0 |
| draw_split | 23.95 | 0.04 | 1.59 | 107 | 31.68 | 7.57 | 2164 | 402565 | 25 | 436 | 0 | 0 |
| draw_cpu_pad | 22.80 | 0.00 | 0.43 | 102 | 30.21 | 7.23 | 1084 | 402565 | 25 | 436 | 0 | 0 |
| lodblk_lod_off | 22.44 | 0.06 | 0.08 | 100 | 28.49 | 5.87 | 576 | 402565 | 166 | 436 | 0 | 0 |
| governor | 22.41 | 0.05 | 0.05 | 100 | 28.66 | 6.05 | 576 | 402565 | 166 | 436 | 0 | 0 |
| v3b_off | 22.76 | 0.03 | 0.40 | 102 | 30.49 | 7.56 | 1084 | 402565 | 25 | 436 | 0 | 0 |
| inst_off | 22.73 | 0.02 | 0.37 | 102 | 29.00 | 6.08 | 1084 | 402565 | 25 | 436 | 0 | 0 |
| baseline_end | 22.40 | 0.01 | 0.04 | 100 | 28.25 | 5.64 | 576 | 402565 | 166 | 436 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (5%)
- fragment shading (baseline - flat_frag): 8.57 ms (38%); vertex + raster + HSR floor 13.79 ms
- pixel-proportional work from the 1/4-area viewport: 7.49 ms (33%), rest 14.87 ms
- vertex-bound floor (flat_half_res - clear_only): 11.73 ms
- terrain: +2.89 ms (+13%) [terrain_off]
- full-detail statics: +6.61 ms (+30%) [statics_off]
- actors: +0.75 ms (+3%) [actors_off]
- object LOD: +4.55 ms (+20%) [lod_off]
- tree LOD cards: +0.58 ms (+3%) [treelod_off]
- grass: +1.47 ms (+7%) [grass_off]
- water: +0.04 ms (+0%) [water_off]
- sky + clouds: +1.13 ms (+5%) [sky_off]
- blended (effects): +0.13 ms (+1%) [blended_off]
- all alpha-tested draws: +6.58 ms (+29%) [discard_off]
- discard instruction (vs opaque): +5.49 ms (+25%) [no_discard]
- lighting/fog/grade in lit fragment programs: +4.33 ms (+19%) [unlit_frag]
- normal mapping: +0.96 ms (+4%) [no_normalmap]
- specular: +0.13 ms (+1%) [no_specular]
- terrain layers 2-5: +2.25 ms (+10%) [terrain_1layer]
- texture fetch bandwidth: +1.20 ms (+5%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.60 ms (+3%) [tex_lod_bias]
- point lights (T-P3): -0.05 ms (-0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +4.27 ms (+19%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +8.66 ms (+39%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.09 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.32 ms saved (+1%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +2.50 ms saved (+11%) [mesh_lod_off]
- T-V3 per-draw block static vertex programs (legacy minus T-V3): +1.47 ms saved (+7%) [vs_legacy]
- T-D1 LOD-block levels (full-detail blocks minus levels): +0.08 ms saved (+0%) [lodblk_lod_off]
- T-D1 fixed per-draw cost (same state, degenerate triangle): +1490 us for 1592 extra draws = 0.94 us/draw -> 0.54 ms (2%) of this pose's 576 draws [draw_dup]
- T-D1 per-draw cost incl. per-tile state (draw split in two; + shared vertices): +1595 us for 1588 extra draws = 1.00 us/draw -> 0.58 ms (3%) of this pose's 576 draws [draw_split]
- T-D1 control (draw_dup's CPU block build, no draw): +0.43 ms (~0 = GPU time does not depend on CPU submit time; else read dup/split against it) [draw_cpu_pad]
- run-1 timing method vs clean: 27.53 vs 22.36 ms (+5.17 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.04 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_overlook

Pose [17500, -53500, 4600] yaw 30.0 pitch -15.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 79716/81920 KB, main 26286/32768 KB; textures 737 (no mips 0, in main 93), meshes in main 61.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 24.14 | 0.01 | 0.00 | 100 | 30.75 | 6.42 | 683 | 459988 | 129 | 386 | 0 | 0 |
| baseline_run1 | 26.65 | 0.01 | 2.51 | 110 | 33.35 | 6.51 | 683 | 459988 | 129 | 386 | 0 | 0 |
| clear_only | 1.05 | 0.01 | -23.09 | 4 | 4.50 | 3.29 | 0 | 0 | 2 | 0 | 1219 | 0 |
| flat_frag | 15.41 | 0.01 | -8.74 | 64 | 21.97 | 6.39 | 1219 | 459988 | 24 | 0 | 0 | 0 |
| half_res_viewport | 20.09 | 0.19 | -4.05 | 83 | 26.93 | 6.63 | 683 | 459988 | 129 | 386 | 0 | 0 |
| flat_half_res | 15.01 | 0.03 | -9.13 | 62 | 21.57 | 6.38 | 1219 | 459988 | 24 | 0 | 0 | 0 |
| no_discard | 18.69 | 0.00 | -5.45 | 77 | 25.67 | 6.80 | 911 | 459988 | 87 | 386 | 0 | 0 |
| unlit_frag | 19.25 | 0.02 | -4.89 | 80 | 26.35 | 6.92 | 1219 | 459988 | 24 | 134 | 0 | 0 |
| no_normalmap | 22.60 | 0.03 | -1.55 | 94 | 29.60 | 6.84 | 991 | 459988 | 65 | 339 | 0 | 0 |
| no_specular | 23.74 | 0.01 | -0.40 | 98 | 30.61 | 6.67 | 801 | 459988 | 93 | 386 | 0 | 0 |
| terrain_1layer | 21.76 | 0.01 | -2.39 | 90 | 28.38 | 6.42 | 683 | 459988 | 129 | 201 | 0 | 0 |
| terrain_off | 21.23 | 0.03 | -2.92 | 88 | 27.54 | 6.14 | 556 | 394964 | 128 | 184 | 127 | 0 |
| statics_off | 15.09 | 0.02 | -9.05 | 63 | 19.65 | 4.38 | 282 | 301596 | 20 | 273 | 937 | 0 |
| occlusion_off | 24.17 | 0.03 | 0.03 | 100 | 30.80 | 6.47 | 683 | 459988 | 129 | 386 | 0 | 0 |
| actors_off | 23.54 | 0.03 | -0.61 | 97 | 30.19 | 6.48 | 660 | 444885 | 122 | 363 | 23 | 0 |
| lod_off | 19.56 | 0.00 | -4.58 | 81 | 26.20 | 6.45 | 646 | 250421 | 128 | 350 | 37 | 0 |
| treelod_off | 22.61 | 0.07 | -1.53 | 94 | 29.18 | 6.38 | 616 | 454906 | 128 | 385 | 67 | 0 |
| grass_off | 24.17 | 0.06 | 0.03 | 100 | 30.95 | 6.59 | 681 | 459934 | 128 | 384 | 2 | 0 |
| water_off | 23.97 | 0.03 | -0.18 | 99 | 30.69 | 6.54 | 664 | 456144 | 127 | 385 | 19 | 0 |
| sky_off | 23.47 | 0.04 | -0.67 | 97 | 30.24 | 6.59 | 682 | 458644 | 128 | 384 | 1 | 0 |
| blended_off | 23.96 | 0.04 | -0.18 | 99 | 30.66 | 6.54 | 671 | 457308 | 123 | 371 | 12 | 0 |
| discard_off | 16.73 | 0.04 | -7.42 | 69 | 22.45 | 5.55 | 439 | 381407 | 81 | 344 | 472 | 0 |
| tex_tiny | 22.95 | 0.01 | -1.19 | 95 | 29.64 | 6.51 | 683 | 459988 | 129 | 5 | 0 | 0 |
| tex_lod_bias | 23.24 | 0.01 | -0.90 | 96 | 30.05 | 6.63 | 683 | 459988 | 129 | 386 | 0 | 0 |
| depth_store | 24.39 | 0.06 | 0.25 | 101 | 31.16 | 6.61 | 683 | 459988 | 129 | 386 | 0 | 32640 |
| no_point_lights | 24.18 | 0.02 | 0.03 | 100 | 30.95 | 6.61 | 683 | 459988 | 129 | 386 | 0 | 0 |
| no_point_lights_unlit | 19.28 | 0.00 | -4.87 | 80 | 26.52 | 7.08 | 1219 | 459988 | 24 | 134 | 0 | 0 |
| flat_no_blend | 15.31 | 0.00 | -8.84 | 63 | 21.87 | 6.38 | 1207 | 457308 | 18 | 0 | 12 | 0 |
| pl_framewide | 24.15 | 0.04 | 0.00 | 100 | 30.89 | 6.58 | 683 | 459988 | 129 | 386 | 0 | 0 |
| terrain_rowmajor | 24.49 | 0.00 | 0.34 | 101 | 31.25 | 6.59 | 683 | 459988 | 129 | 386 | 0 | 0 |
| mesh_lod_off | 27.94 | 0.03 | 3.79 | 116 | 34.06 | 5.94 | 829 | 628737 | 127 | 386 | 0 | 0 |
| vs_legacy | 25.87 | 0.03 | 1.73 | 107 | 32.55 | 6.51 | 1219 | 459988 | 24 | 386 | 0 | 0 |
| draw_dup | 25.36 | 0.06 | 1.22 | 105 | 34.05 | 8.51 | 2438 | 459988 | 24 | 386 | 0 | 0 |
| draw_split | 25.34 | 0.02 | 1.20 | 105 | 34.07 | 8.56 | 2438 | 459988 | 24 | 386 | 0 | 0 |
| draw_cpu_pad | 24.33 | 0.00 | 0.18 | 101 | 32.63 | 8.09 | 1219 | 459988 | 24 | 386 | 0 | 0 |
| lodblk_lod_off | 24.16 | 0.03 | 0.02 | 100 | 30.94 | 6.60 | 683 | 459988 | 129 | 386 | 0 | 0 |
| governor | 24.15 | 0.01 | 0.01 | 100 | 31.16 | 6.82 | 683 | 459988 | 129 | 386 | 0 | 0 |
| v3b_off | 24.34 | 0.04 | 0.19 | 101 | 33.16 | 8.64 | 1219 | 459988 | 24 | 386 | 0 | 0 |
| inst_off | 24.34 | 0.03 | 0.20 | 101 | 31.52 | 7.00 | 1219 | 459988 | 24 | 386 | 0 | 0 |
| baseline_end | 24.15 | 0.03 | 0.01 | 100 | 30.80 | 6.50 | 683 | 459988 | 129 | 386 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (4%)
- fragment shading (baseline - flat_frag): 8.74 ms (36%); vertex + raster + HSR floor 15.41 ms
- pixel-proportional work from the 1/4-area viewport: 5.40 ms (22%), rest 18.74 ms
- vertex-bound floor (flat_half_res - clear_only): 13.96 ms
- terrain: +2.92 ms (+12%) [terrain_off]
- full-detail statics: +9.05 ms (+37%) [statics_off]
- actors: +0.61 ms (+3%) [actors_off]
- object LOD: +4.58 ms (+19%) [lod_off]
- tree LOD cards: +1.53 ms (+6%) [treelod_off]
- grass: -0.03 ms (-0%) [grass_off]
- water: +0.18 ms (+1%) [water_off]
- sky + clouds: +0.67 ms (+3%) [sky_off]
- blended (effects): +0.18 ms (+1%) [blended_off]
- all alpha-tested draws: +7.42 ms (+31%) [discard_off]
- discard instruction (vs opaque): +5.45 ms (+23%) [no_discard]
- lighting/fog/grade in lit fragment programs: +4.89 ms (+20%) [unlit_frag]
- normal mapping: +1.55 ms (+6%) [no_normalmap]
- specular: +0.40 ms (+2%) [no_specular]
- terrain layers 2-5: +2.39 ms (+10%) [terrain_1layer]
- texture fetch bandwidth: +1.19 ms (+5%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.90 ms (+4%) [tex_lod_bias]
- point lights (T-P3): -0.03 ms (-0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +4.87 ms (+20%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +8.84 ms (+37%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.00 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.34 ms saved (+1%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +3.79 ms saved (+16%) [mesh_lod_off]
- T-V3 per-draw block static vertex programs (legacy minus T-V3): +1.73 ms saved (+7%) [vs_legacy]
- T-D1 LOD-block levels (full-detail blocks minus levels): +0.02 ms saved (+0%) [lodblk_lod_off]
- T-D1 fixed per-draw cost (same state, degenerate triangle): +1219 us for 1755 extra draws = 0.69 us/draw -> 0.47 ms (2%) of this pose's 683 draws [draw_dup]
- T-D1 per-draw cost incl. per-tile state (draw split in two; + shared vertices): +1198 us for 1755 extra draws = 0.68 us/draw -> 0.47 ms (2%) of this pose's 683 draws [draw_split]
- T-D1 control (draw_dup's CPU block build, no draw): +0.18 ms (~0 = GPU time does not depend on CPU submit time; else read dup/split against it) [draw_cpu_pad]
- run-1 timing method vs clean: 26.65 vs 24.14 ms (+2.51 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.01 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_inn

Pose [-285, -168, 118] yaw -60.0 pitch -5.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 80271/81920 KB, main 24821/32768 KB; textures 777 (no mips 0, in main 82), meshes in main 41.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 19.15 | 0.02 | 0.00 | 100 | 22.11 | 2.81 | 404 | 99352 | 55 | 222 | 0 | 0 |
| baseline_run1 | 30.37 | 0.05 | 11.23 | 159 | 33.37 | 2.84 | 404 | 99352 | 55 | 222 | 0 | 0 |
| clear_only | 1.06 | 0.02 | -18.09 | 6 | 2.60 | 1.39 | 0 | 0 | 2 | 0 | 438 | 0 |
| flat_frag | 7.43 | 0.00 | -11.72 | 39 | 10.13 | 2.54 | 438 | 99352 | 29 | 0 | 0 | 0 |
| half_res_viewport | 12.18 | 0.02 | -6.97 | 64 | 15.20 | 2.86 | 404 | 99352 | 55 | 222 | 0 | 0 |
| flat_half_res | 6.93 | 0.02 | -12.22 | 36 | 9.65 | 2.55 | 438 | 99352 | 29 | 0 | 0 | 0 |
| no_discard | 12.97 | 0.00 | -6.18 | 68 | 16.02 | 2.87 | 405 | 99352 | 53 | 222 | 0 | 0 |
| unlit_frag | 8.95 | 0.02 | -10.19 | 47 | 11.88 | 2.78 | 438 | 99352 | 32 | 126 | 0 | 0 |
| no_normalmap | 11.62 | 0.02 | -7.53 | 61 | 14.57 | 2.79 | 437 | 99352 | 33 | 131 | 0 | 0 |
| no_specular | 19.02 | 0.02 | -0.12 | 99 | 22.07 | 2.87 | 424 | 99352 | 36 | 222 | 0 | 0 |
| terrain_1layer | 19.15 | 0.01 | 0.01 | 100 | 22.22 | 2.88 | 404 | 99352 | 55 | 222 | 0 | 0 |
| terrain_off | 19.16 | 0.02 | 0.01 | 100 | 22.23 | 2.90 | 404 | 99352 | 55 | 222 | 0 | 0 |
| statics_off | 10.14 | 0.06 | -9.00 | 53 | 12.08 | 1.74 | 77 | 34344 | 24 | 66 | 361 | 0 |
| occlusion_off | 19.15 | 0.02 | 0.01 | 100 | 22.11 | 2.79 | 404 | 99352 | 55 | 222 | 0 | 0 |
| actors_off | 15.73 | 0.01 | -3.42 | 82 | 18.54 | 2.62 | 344 | 66240 | 46 | 171 | 60 | 0 |
| lod_off | 19.17 | 0.03 | 0.03 | 100 | 22.22 | 2.89 | 404 | 99352 | 55 | 222 | 0 | 0 |
| treelod_off | 19.17 | 0.01 | 0.02 | 100 | 22.25 | 2.90 | 404 | 99352 | 55 | 222 | 0 | 0 |
| grass_off | 19.18 | 0.01 | 0.04 | 100 | 22.22 | 2.87 | 404 | 99352 | 55 | 222 | 0 | 0 |
| water_off | 19.17 | 0.03 | 0.02 | 100 | 22.23 | 2.88 | 404 | 99352 | 55 | 222 | 0 | 0 |
| sky_off | 19.17 | 0.01 | 0.03 | 100 | 22.23 | 2.90 | 404 | 99352 | 55 | 222 | 0 | 0 |
| blended_off | 17.85 | 0.04 | -1.29 | 93 | 20.72 | 2.71 | 367 | 94256 | 36 | 183 | 37 | 0 |
| discard_off | 17.39 | 0.03 | -1.75 | 91 | 20.30 | 2.72 | 360 | 87380 | 48 | 205 | 45 | 0 |
| tex_tiny | 18.73 | 0.03 | -0.42 | 98 | 21.74 | 2.84 | 404 | 99352 | 55 | 2 | 0 | 0 |
| tex_lod_bias | 19.15 | 0.06 | 0.01 | 100 | 22.24 | 2.90 | 404 | 99352 | 55 | 222 | 0 | 0 |
| depth_store | 19.34 | 0.01 | 0.20 | 101 | 22.40 | 2.89 | 404 | 99352 | 55 | 222 | 0 | 32640 |
| no_point_lights | 12.13 | 0.02 | -7.01 | 63 | 14.90 | 2.60 | 258 | 99352 | 72 | 192 | 0 | 0 |
| no_point_lights_unlit | 6.89 | 0.01 | -12.26 | 36 | 9.73 | 2.67 | 438 | 99352 | 30 | 110 | 0 | 0 |
| flat_no_blend | 6.91 | 0.00 | -12.23 | 36 | 9.50 | 2.41 | 401 | 94256 | 13 | 0 | 37 | 0 |
| pl_framewide | 19.56 | 0.01 | 0.42 | 102 | 22.25 | 2.53 | 438 | 99352 | 29 | 190 | 0 | 0 |
| terrain_rowmajor | 19.16 | 0.02 | 0.01 | 100 | 22.20 | 2.88 | 404 | 99352 | 55 | 222 | 0 | 0 |
| mesh_lod_off | 20.39 | 0.01 | 1.25 | 107 | 23.07 | 2.51 | 408 | 152840 | 51 | 222 | 0 | 0 |
| vs_legacy | 19.30 | 0.00 | 0.16 | 101 | 22.29 | 2.82 | 438 | 99352 | 32 | 222 | 0 | 0 |
| draw_dup | 20.14 | 0.02 | 1.00 | 105 | 23.70 | 3.37 | 876 | 99352 | 32 | 222 | 0 | 0 |
| draw_split | 20.32 | 0.05 | 1.18 | 106 | 23.86 | 3.37 | 876 | 99352 | 32 | 222 | 0 | 0 |
| draw_cpu_pad | 19.17 | 0.02 | 0.03 | 100 | 22.33 | 2.99 | 438 | 99352 | 32 | 222 | 0 | 0 |
| lodblk_lod_off | 19.17 | 0.01 | 0.03 | 100 | 22.23 | 2.89 | 404 | 99352 | 55 | 222 | 0 | 0 |
| governor | 19.17 | 0.05 | 0.02 | 100 | 22.28 | 2.94 | 404 | 99352 | 55 | 222 | 0 | 0 |
| v3b_off | 19.17 | 0.00 | 0.02 | 100 | 22.43 | 3.09 | 438 | 99352 | 32 | 222 | 0 | 0 |
| inst_off | 19.18 | 0.01 | 0.04 | 100 | 22.16 | 2.81 | 438 | 99352 | 32 | 222 | 0 | 0 |
| baseline_end | 19.17 | 0.02 | 0.03 | 100 | 22.17 | 2.81 | 404 | 99352 | 55 | 222 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.06 ms (6%)
- fragment shading (baseline - flat_frag): 11.72 ms (61%); vertex + raster + HSR floor 7.43 ms
- pixel-proportional work from the 1/4-area viewport: 9.29 ms (49%), rest 9.85 ms
- vertex-bound floor (flat_half_res - clear_only): 5.87 ms
- terrain: -0.01 ms (-0%) [terrain_off]
- full-detail statics: +9.00 ms (+47%) [statics_off]
- actors: +3.42 ms (+18%) [actors_off]
- object LOD: -0.03 ms (-0%) [lod_off]
- tree LOD cards: -0.02 ms (-0%) [treelod_off]
- grass: -0.04 ms (-0%) [grass_off]
- water: -0.02 ms (-0%) [water_off]
- sky + clouds: -0.03 ms (-0%) [sky_off]
- blended (effects): +1.29 ms (+7%) [blended_off]
- all alpha-tested draws: +1.75 ms (+9%) [discard_off]
- discard instruction (vs opaque): +6.18 ms (+32%) [no_discard]
- lighting/fog/grade in lit fragment programs: +10.19 ms (+53%) [unlit_frag]
- normal mapping: +7.53 ms (+39%) [no_normalmap]
- specular: +0.12 ms (+1%) [no_specular]
- terrain layers 2-5: -0.01 ms (-0%) [terrain_1layer]
- texture fetch bandwidth: +0.42 ms (+2%) [tex_tiny]
- fine mips (coarse LOD bias saves): -0.01 ms (-0%) [tex_lod_bias]
- point lights (T-P3): +7.01 ms (+37%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +12.26 ms (+64%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +12.23 ms (+64%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.42 ms saved (+2%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.01 ms saved (+0%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +1.25 ms saved (+7%) [mesh_lod_off]
- T-V3 per-draw block static vertex programs (legacy minus T-V3): +0.16 ms saved (+1%) [vs_legacy]
- T-D1 LOD-block levels (full-detail blocks minus levels): +0.03 ms saved (+0%) [lodblk_lod_off]
- T-D1 fixed per-draw cost (same state, degenerate triangle): +998 us for 472 extra draws = 2.12 us/draw -> 0.85 ms (4%) of this pose's 404 draws [draw_dup]
- T-D1 per-draw cost incl. per-tile state (draw split in two; + shared vertices): +1176 us for 472 extra draws = 2.49 us/draw -> 1.01 ms (5%) of this pose's 404 draws [draw_split]
- T-D1 control (draw_dup's CPU block build, no draw): +0.03 ms (~0 = GPU time does not depend on CPU submit time; else read dup/split against it) [draw_cpu_pad]
- run-1 timing method vs clean: 30.37 vs 19.15 ms (+11.23 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.03 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## Summary

| pose | baseline ms | floor ms | fragment ms | pixel-proportional ms |
|---|---:|---:|---:|---:|
| riverwood_bridge | 27.53 | 1.05 | 9.50 | 8.46 |
| whiterun_vista | 22.58 | 1.05 | 8.69 | 5.07 |
| meadow_grass | 22.36 | 1.05 | 8.57 | 7.49 |
| riverwood_overlook | 24.14 | 1.05 | 8.74 | 5.40 |
| riverwood_inn | 19.15 | 1.06 | 11.72 | 9.29 |
