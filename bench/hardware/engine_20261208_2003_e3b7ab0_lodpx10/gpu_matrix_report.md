# GPU attribution matrix

Label: **HARDWARE**; build e3b7ab0; 320 rows.

Samples per row 16, warm-up 6 frames, passes 2, run time 263.0 s.

GPU time = sampled frame, sceGxmEndScene -> fragment done, median per row, then median over passes (`clean` timing: vblank 0, display queue drained, GPU idle at scene start). Scene = sceGxmBeginScene -> done (includes vertex work overlapped with CPU submission). Spread = max - min over passes.


## riverwood_bridge

Pose [21600, -45600, -3] yaw 20.0 pitch 0.0 hour 12.0, settled at frame 260. GPU memory: CDRAM 69834/81920 KB, main 8312/32768 KB; textures 438 (no mips 0, in main 0), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 28.61 | 0.06 | 0.00 | 100 | 35.35 | 6.57 | 1168 | 521111 | 38 | 659 | 0 | 0 |
| baseline_run1 | 28.61 | 0.06 | 0.00 | 100 | 35.56 | 6.79 | 1168 | 521111 | 38 | 659 | 0 | 0 |
| clear_only | 1.06 | 0.02 | -27.54 | 4 | 4.77 | 3.55 | 0 | 0 | 2 | 0 | 1168 | 0 |
| flat_frag | 19.26 | 0.03 | -9.35 | 67 | 25.08 | 5.66 | 1168 | 521111 | 34 | 0 | 0 | 0 |
| half_res_viewport | 21.93 | 0.23 | -6.68 | 77 | 28.76 | 6.70 | 1168 | 521111 | 38 | 659 | 0 | 0 |
| flat_half_res | 17.50 | 0.04 | -11.10 | 61 | 23.33 | 5.64 | 1168 | 521111 | 34 | 0 | 0 | 0 |
| no_discard | 21.96 | 0.04 | -6.65 | 77 | 28.72 | 6.58 | 1168 | 521111 | 38 | 659 | 0 | 0 |
| unlit_frag | 22.81 | 0.16 | -5.80 | 80 | 29.16 | 6.21 | 1168 | 521111 | 38 | 201 | 0 | 0 |
| no_normalmap | 23.63 | 0.03 | -4.97 | 83 | 30.24 | 6.45 | 1168 | 521111 | 37 | 587 | 0 | 0 |
| no_specular | 27.58 | 0.05 | -1.03 | 96 | 34.29 | 6.56 | 1168 | 521111 | 37 | 659 | 0 | 0 |
| terrain_1layer | 28.29 | 0.03 | -0.32 | 99 | 34.77 | 6.32 | 1168 | 521111 | 38 | 285 | 0 | 0 |
| terrain_off | 26.53 | 0.04 | -2.08 | 93 | 32.60 | 5.91 | 970 | 419735 | 37 | 270 | 198 | 0 |
| statics_off | 16.18 | 0.01 | -12.43 | 57 | 21.17 | 4.80 | 361 | 303421 | 22 | 503 | 807 | 0 |
| occlusion_off | 28.61 | 0.00 | 0.00 | 100 | 35.31 | 6.54 | 1168 | 521111 | 38 | 659 | 0 | 0 |
| actors_off | 27.11 | 0.02 | -1.50 | 95 | 33.75 | 6.46 | 1123 | 492280 | 33 | 622 | 45 | 0 |
| lod_off | 24.42 | 0.00 | -4.19 | 85 | 31.13 | 6.58 | 1135 | 365356 | 37 | 635 | 33 | 0 |
| treelod_off | 28.35 | 0.00 | -0.26 | 99 | 35.10 | 6.62 | 1145 | 518293 | 37 | 658 | 23 | 0 |
| grass_off | 28.60 | 0.04 | -0.01 | 100 | 35.43 | 6.64 | 1168 | 521111 | 38 | 659 | 0 | 0 |
| water_off | 28.49 | 0.03 | -0.12 | 100 | 35.26 | 6.60 | 1153 | 519529 | 37 | 658 | 15 | 0 |
| sky_off | 28.07 | 0.06 | -0.54 | 98 | 34.86 | 6.62 | 1167 | 519767 | 37 | 657 | 1 | 0 |
| blended_off | 27.82 | 0.07 | -0.78 | 97 | 34.35 | 6.38 | 1104 | 505289 | 18 | 573 | 64 | 0 |
| discard_off | 19.09 | 0.03 | -9.52 | 67 | 24.99 | 5.74 | 772 | 415078 | 32 | 614 | 396 | 0 |
| tex_tiny | 27.83 | 0.05 | -0.77 | 97 | 34.51 | 6.51 | 1168 | 521111 | 38 | 5 | 0 | 0 |
| tex_lod_bias | 28.34 | 0.03 | -0.27 | 99 | 35.15 | 6.63 | 1168 | 521111 | 38 | 659 | 0 | 0 |
| depth_store | 28.84 | 0.06 | 0.23 | 101 | 35.65 | 6.64 | 1168 | 521111 | 38 | 659 | 0 | 32640 |
| no_point_lights | 26.93 | 0.03 | -1.67 | 94 | 33.18 | 6.09 | 1168 | 521111 | 35 | 648 | 0 | 0 |
| no_point_lights_unlit | 22.09 | 0.03 | -6.52 | 77 | 27.87 | 5.59 | 1168 | 521111 | 35 | 194 | 0 | 0 |
| flat_no_blend | 18.46 | 0.00 | -10.14 | 65 | 24.10 | 5.46 | 1104 | 505289 | 18 | 0 | 64 | 0 |
| pl_framewide | 34.98 | 0.01 | 6.37 | 122 | 41.36 | 6.20 | 1168 | 521111 | 34 | 644 | 0 | 0 |
| terrain_rowmajor | 29.27 | 0.03 | 0.67 | 102 | 36.09 | 6.67 | 1168 | 521111 | 38 | 659 | 0 | 0 |
| mesh_lod_off | 30.73 | 0.09 | 2.13 | 107 | 36.59 | 5.68 | 1168 | 610501 | 38 | 659 | 0 | 0 |
| baseline_end | 28.58 | 0.00 | -0.03 | 100 | 35.27 | 6.53 | 1168 | 521111 | 38 | 659 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.06 ms (4%)
- fragment shading (baseline - flat_frag): 9.35 ms (33%); vertex + raster + HSR floor 19.26 ms
- pixel-proportional work from the 1/4-area viewport: 8.91 ms (31%), rest 19.70 ms
- vertex-bound floor (flat_half_res - clear_only): 16.44 ms
- terrain: +2.08 ms (+7%) [terrain_off]
- full-detail statics: +12.43 ms (+43%) [statics_off]
- actors: +1.50 ms (+5%) [actors_off]
- object LOD: +4.19 ms (+15%) [lod_off]
- tree LOD cards: +0.26 ms (+1%) [treelod_off]
- grass: +0.01 ms (+0%) [grass_off]
- water: +0.12 ms (+0%) [water_off]
- sky + clouds: +0.54 ms (+2%) [sky_off]
- blended (effects): +0.78 ms (+3%) [blended_off]
- all alpha-tested draws: +9.52 ms (+33%) [discard_off]
- discard instruction (vs opaque): +6.65 ms (+23%) [no_discard]
- lighting/fog/grade in lit fragment programs: +5.80 ms (+20%) [unlit_frag]
- normal mapping: +4.97 ms (+17%) [no_normalmap]
- specular: +1.03 ms (+4%) [no_specular]
- terrain layers 2-5: +0.32 ms (+1%) [terrain_1layer]
- texture fetch bandwidth: +0.77 ms (+3%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.27 ms (+1%) [tex_lod_bias]
- point lights (T-P3): +1.67 ms (+6%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +6.52 ms (+23%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +10.14 ms (+35%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +6.37 ms saved (+22%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.67 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +2.13 ms saved (+7%) [mesh_lod_off]
- run-1 timing method vs clean: 28.61 vs 28.61 ms (+0.00 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.03 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## whiterun_vista

Pose [24500, -30500, 1600] yaw -15.0 pitch -6.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 79060/81920 KB, main 8312/32768 KB; textures 490 (no mips 0, in main 0), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 22.15 | 0.01 | 0.00 | 100 | 25.82 | 3.50 | 668 | 389868 | 18 | 477 | 0 | 0 |
| baseline_run1 | 29.75 | 0.03 | 7.60 | 134 | 33.36 | 3.45 | 668 | 389868 | 18 | 477 | 0 | 0 |
| clear_only | 1.05 | 0.00 | -21.09 | 5 | 2.96 | 1.76 | 0 | 0 | 2 | 0 | 668 | 0 |
| flat_frag | 13.60 | 0.00 | -8.55 | 61 | 16.66 | 2.89 | 668 | 389868 | 18 | 0 | 0 | 0 |
| half_res_viewport | 18.32 | 0.03 | -3.82 | 83 | 22.02 | 3.54 | 668 | 389868 | 18 | 477 | 0 | 0 |
| flat_half_res | 13.46 | 0.03 | -8.69 | 61 | 16.51 | 2.90 | 668 | 389868 | 18 | 0 | 0 | 0 |
| no_discard | 17.05 | 0.01 | -5.10 | 77 | 20.77 | 3.54 | 668 | 389868 | 18 | 477 | 0 | 0 |
| unlit_frag | 18.58 | 0.06 | -3.57 | 84 | 21.90 | 3.15 | 668 | 389868 | 18 | 84 | 0 | 0 |
| no_normalmap | 21.40 | 0.01 | -0.75 | 97 | 25.05 | 3.49 | 668 | 389868 | 16 | 451 | 0 | 0 |
| no_specular | 22.13 | 0.09 | -0.02 | 100 | 25.81 | 3.53 | 668 | 389868 | 17 | 477 | 0 | 0 |
| terrain_1layer | 20.58 | 0.07 | -1.57 | 93 | 24.00 | 3.24 | 668 | 389868 | 18 | 119 | 0 | 0 |
| terrain_off | 16.75 | 0.01 | -5.40 | 76 | 19.74 | 2.83 | 458 | 282348 | 17 | 100 | 210 | 0 |
| statics_off | 14.86 | 0.01 | -7.28 | 67 | 17.79 | 2.78 | 300 | 247565 | 14 | 424 | 368 | 0 |
| occlusion_off | 22.20 | 0.03 | 0.05 | 100 | 25.84 | 3.50 | 668 | 389868 | 18 | 477 | 0 | 0 |
| actors_off | 21.56 | 0.07 | -0.59 | 97 | 25.17 | 3.46 | 645 | 374765 | 14 | 456 | 23 | 0 |
| lod_off | 19.50 | 0.04 | -2.65 | 88 | 23.16 | 3.49 | 648 | 271115 | 17 | 459 | 20 | 0 |
| treelod_off | 21.38 | 0.02 | -0.77 | 97 | 25.01 | 3.46 | 635 | 386664 | 17 | 476 | 33 | 0 |
| grass_off | 22.10 | 0.01 | -0.05 | 100 | 25.79 | 3.54 | 663 | 389478 | 17 | 475 | 5 | 0 |
| water_off | 22.14 | 0.01 | -0.01 | 100 | 25.85 | 3.52 | 663 | 389374 | 17 | 476 | 5 | 0 |
| sky_off | 20.09 | 0.00 | -2.06 | 91 | 23.77 | 3.53 | 667 | 388524 | 17 | 475 | 1 | 0 |
| blended_off | 22.05 | 0.01 | -0.10 | 100 | 25.70 | 3.49 | 658 | 387850 | 15 | 465 | 10 | 0 |
| discard_off | 15.67 | 0.01 | -6.48 | 71 | 18.96 | 3.13 | 477 | 326484 | 13 | 454 | 191 | 0 |
| tex_tiny | 21.41 | 0.07 | -0.73 | 97 | 24.97 | 3.44 | 668 | 389868 | 18 | 5 | 0 | 0 |
| tex_lod_bias | 21.78 | 0.04 | -0.37 | 98 | 25.52 | 3.55 | 668 | 389868 | 18 | 477 | 0 | 0 |
| depth_store | 22.33 | 0.03 | 0.18 | 101 | 26.03 | 3.56 | 668 | 389868 | 18 | 477 | 0 | 32640 |
| no_point_lights | 22.12 | 0.07 | -0.02 | 100 | 25.82 | 3.54 | 668 | 389868 | 18 | 477 | 0 | 0 |
| no_point_lights_unlit | 18.57 | 0.05 | -3.57 | 84 | 21.91 | 3.17 | 668 | 389868 | 18 | 84 | 0 | 0 |
| flat_no_blend | 13.48 | 0.08 | -8.67 | 61 | 16.53 | 2.86 | 658 | 387850 | 15 | 0 | 10 | 0 |
| pl_framewide | 22.17 | 0.02 | 0.03 | 100 | 25.95 | 3.59 | 668 | 389868 | 18 | 477 | 0 | 0 |
| terrain_rowmajor | 22.77 | 0.09 | 0.63 | 103 | 26.52 | 3.60 | 668 | 389868 | 18 | 477 | 0 | 0 |
| mesh_lod_off | 23.02 | 0.09 | 0.87 | 104 | 26.31 | 3.13 | 668 | 430520 | 18 | 477 | 0 | 0 |
| baseline_end | 22.15 | 0.01 | 0.01 | 100 | 25.82 | 3.51 | 668 | 389868 | 18 | 477 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (5%)
- fragment shading (baseline - flat_frag): 8.55 ms (39%); vertex + raster + HSR floor 13.60 ms
- pixel-proportional work from the 1/4-area viewport: 5.10 ms (23%), rest 17.05 ms
- vertex-bound floor (flat_half_res - clear_only): 12.40 ms
- terrain: +5.40 ms (+24%) [terrain_off]
- full-detail statics: +7.28 ms (+33%) [statics_off]
- actors: +0.59 ms (+3%) [actors_off]
- object LOD: +2.65 ms (+12%) [lod_off]
- tree LOD cards: +0.77 ms (+3%) [treelod_off]
- grass: +0.05 ms (+0%) [grass_off]
- water: +0.01 ms (+0%) [water_off]
- sky + clouds: +2.06 ms (+9%) [sky_off]
- blended (effects): +0.10 ms (+0%) [blended_off]
- all alpha-tested draws: +6.48 ms (+29%) [discard_off]
- discard instruction (vs opaque): +5.10 ms (+23%) [no_discard]
- lighting/fog/grade in lit fragment programs: +3.57 ms (+16%) [unlit_frag]
- normal mapping: +0.75 ms (+3%) [no_normalmap]
- specular: +0.02 ms (+0%) [no_specular]
- terrain layers 2-5: +1.57 ms (+7%) [terrain_1layer]
- texture fetch bandwidth: +0.73 ms (+3%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.37 ms (+2%) [tex_lod_bias]
- point lights (T-P3): +0.02 ms (+0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +3.57 ms (+16%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +8.67 ms (+39%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.03 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.63 ms saved (+3%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +0.87 ms saved (+4%) [mesh_lod_off]
- run-1 timing method vs clean: 29.75 vs 22.15 ms (+7.60 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.01 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## meadow_grass

Pose [14336, -22528, -3280] yaw 0.0 pitch -8.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 81811/81920 KB, main 16763/32768 KB; textures 594 (no mips 0, in main 75), meshes in main 22.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 21.84 | 0.08 | 0.00 | 100 | 27.37 | 5.37 | 1060 | 314923 | 22 | 415 | 0 | 0 |
| baseline_run1 | 27.74 | 0.10 | 5.91 | 127 | 33.29 | 5.39 | 1060 | 314923 | 22 | 415 | 0 | 0 |
| clear_only | 1.05 | 0.01 | -20.79 | 5 | 4.08 | 2.88 | 0 | 0 | 2 | 0 | 1060 | 0 |
| flat_frag | 12.69 | 0.09 | -9.15 | 58 | 17.49 | 4.64 | 1060 | 314923 | 20 | 0 | 0 | 0 |
| half_res_viewport | 16.17 | 0.01 | -5.66 | 74 | 21.79 | 5.45 | 1060 | 314923 | 22 | 415 | 0 | 0 |
| flat_half_res | 11.82 | 0.02 | -10.02 | 54 | 16.63 | 4.64 | 1060 | 314923 | 20 | 0 | 0 | 0 |
| no_discard | 16.24 | 0.00 | -5.60 | 74 | 21.78 | 5.37 | 1060 | 314923 | 22 | 415 | 0 | 0 |
| unlit_frag | 17.23 | 0.01 | -4.61 | 79 | 22.44 | 5.06 | 1060 | 314923 | 22 | 145 | 0 | 0 |
| no_normalmap | 20.14 | 0.00 | -1.70 | 92 | 25.60 | 5.27 | 1060 | 314923 | 20 | 354 | 0 | 0 |
| no_specular | 21.28 | 0.02 | -0.56 | 97 | 26.80 | 5.37 | 1060 | 314923 | 21 | 415 | 0 | 0 |
| terrain_1layer | 19.60 | 0.06 | -2.24 | 90 | 25.06 | 5.27 | 1060 | 314923 | 22 | 215 | 0 | 0 |
| terrain_off | 18.99 | 0.04 | -2.85 | 87 | 24.18 | 5.04 | 939 | 252971 | 21 | 198 | 121 | 0 |
| statics_off | 13.82 | 0.04 | -8.02 | 63 | 17.63 | 3.65 | 212 | 188842 | 18 | 271 | 848 | 0 |
| occlusion_off | 21.82 | 0.07 | -0.01 | 100 | 27.35 | 5.37 | 1060 | 314923 | 22 | 415 | 0 | 0 |
| actors_off | 21.18 | 0.05 | -0.66 | 97 | 26.71 | 5.34 | 1035 | 295590 | 18 | 393 | 25 | 0 |
| lod_off | 19.34 | 0.04 | -2.50 | 89 | 24.89 | 5.40 | 1044 | 222155 | 21 | 397 | 16 | 0 |
| treelod_off | 21.28 | 0.05 | -0.56 | 97 | 26.84 | 5.40 | 1035 | 311205 | 21 | 414 | 25 | 0 |
| grass_off | 20.29 | 0.00 | -1.55 | 93 | 25.90 | 5.43 | 1048 | 306537 | 21 | 412 | 12 | 0 |
| water_off | 21.82 | 0.04 | -0.02 | 100 | 27.41 | 5.42 | 1053 | 314299 | 19 | 414 | 7 | 0 |
| sky_off | 20.48 | 0.01 | -1.36 | 94 | 26.11 | 5.46 | 1059 | 313579 | 21 | 413 | 1 | 0 |
| blended_off | 21.73 | 0.01 | -0.11 | 99 | 27.29 | 5.42 | 1048 | 312945 | 17 | 398 | 12 | 0 |
| discard_off | 14.96 | 0.03 | -6.88 | 69 | 19.81 | 4.70 | 736 | 254525 | 17 | 369 | 324 | 0 |
| tex_tiny | 20.61 | 0.06 | -1.23 | 94 | 26.19 | 5.40 | 1060 | 314923 | 22 | 5 | 0 | 0 |
| tex_lod_bias | 21.27 | 0.02 | -0.57 | 97 | 26.90 | 5.47 | 1060 | 314923 | 22 | 415 | 0 | 0 |
| depth_store | 22.09 | 0.04 | 0.25 | 101 | 27.74 | 5.47 | 1060 | 314923 | 22 | 415 | 0 | 32640 |
| no_point_lights | 21.88 | 0.00 | 0.04 | 100 | 27.48 | 5.48 | 1060 | 314923 | 22 | 415 | 0 | 0 |
| no_point_lights_unlit | 17.23 | 0.01 | -4.61 | 79 | 22.49 | 5.09 | 1060 | 314923 | 22 | 145 | 0 | 0 |
| flat_no_blend | 12.56 | 0.01 | -9.27 | 58 | 17.38 | 4.64 | 1048 | 312945 | 17 | 0 | 12 | 0 |
| pl_framewide | 21.88 | 0.04 | 0.04 | 100 | 27.58 | 5.51 | 1060 | 314923 | 22 | 415 | 0 | 0 |
| terrain_rowmajor | 22.20 | 0.01 | 0.36 | 102 | 27.89 | 5.50 | 1060 | 314923 | 22 | 415 | 0 | 0 |
| mesh_lod_off | 24.36 | 0.06 | 2.52 | 112 | 28.90 | 4.37 | 1064 | 426209 | 22 | 416 | 0 | 0 |
| baseline_end | 21.85 | 0.04 | 0.01 | 100 | 27.39 | 5.38 | 1060 | 314923 | 22 | 415 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (5%)
- fragment shading (baseline - flat_frag): 9.15 ms (42%); vertex + raster + HSR floor 12.69 ms
- pixel-proportional work from the 1/4-area viewport: 7.55 ms (35%), rest 14.29 ms
- vertex-bound floor (flat_half_res - clear_only): 10.77 ms
- terrain: +2.85 ms (+13%) [terrain_off]
- full-detail statics: +8.02 ms (+37%) [statics_off]
- actors: +0.66 ms (+3%) [actors_off]
- object LOD: +2.50 ms (+11%) [lod_off]
- tree LOD cards: +0.56 ms (+3%) [treelod_off]
- grass: +1.55 ms (+7%) [grass_off]
- water: +0.02 ms (+0%) [water_off]
- sky + clouds: +1.36 ms (+6%) [sky_off]
- blended (effects): +0.11 ms (+1%) [blended_off]
- all alpha-tested draws: +6.88 ms (+31%) [discard_off]
- discard instruction (vs opaque): +5.60 ms (+26%) [no_discard]
- lighting/fog/grade in lit fragment programs: +4.61 ms (+21%) [unlit_frag]
- normal mapping: +1.70 ms (+8%) [no_normalmap]
- specular: +0.56 ms (+3%) [no_specular]
- terrain layers 2-5: +2.24 ms (+10%) [terrain_1layer]
- texture fetch bandwidth: +1.23 ms (+6%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.57 ms (+3%) [tex_lod_bias]
- point lights (T-P3): -0.04 ms (-0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +4.61 ms (+21%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +9.27 ms (+42%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.04 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.36 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +2.52 ms saved (+12%) [mesh_lod_off]
- run-1 timing method vs clean: 27.74 vs 21.84 ms (+5.91 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.01 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_overlook

Pose [17500, -53500, 4600] yaw 30.0 pitch -15.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 81362/81920 KB, main 18578/32768 KB; textures 602 (no mips 0, in main 78), meshes in main 29.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 25.45 | 0.04 | 0.00 | 100 | 31.68 | 6.07 | 1201 | 443229 | 21 | 368 | 0 | 0 |
| baseline_run1 | 27.04 | 0.01 | 1.59 | 106 | 33.33 | 6.15 | 1201 | 443229 | 21 | 368 | 0 | 0 |
| clear_only | 1.05 | 0.00 | -24.39 | 4 | 4.56 | 3.35 | 0 | 0 | 2 | 0 | 1201 | 0 |
| flat_frag | 16.68 | 0.01 | -8.77 | 66 | 22.14 | 5.32 | 1201 | 443229 | 21 | 0 | 0 | 0 |
| half_res_viewport | 20.87 | 0.04 | -4.58 | 82 | 27.21 | 6.16 | 1201 | 443229 | 21 | 368 | 0 | 0 |
| flat_half_res | 16.17 | 0.09 | -9.27 | 64 | 21.68 | 5.33 | 1201 | 443229 | 21 | 0 | 0 | 0 |
| no_discard | 20.00 | 0.01 | -5.45 | 79 | 26.20 | 6.05 | 1201 | 443229 | 21 | 368 | 0 | 0 |
| unlit_frag | 20.35 | 0.01 | -5.10 | 80 | 26.33 | 5.80 | 1201 | 443229 | 21 | 127 | 0 | 0 |
| no_normalmap | 23.29 | 0.01 | -2.16 | 91 | 29.39 | 5.95 | 1201 | 443229 | 19 | 321 | 0 | 0 |
| no_specular | 24.83 | 0.00 | -0.62 | 98 | 31.12 | 6.12 | 1201 | 443229 | 20 | 368 | 0 | 0 |
| terrain_1layer | 23.08 | 0.01 | -2.37 | 91 | 29.39 | 6.13 | 1201 | 443229 | 21 | 186 | 0 | 0 |
| terrain_off | 22.49 | 0.00 | -2.95 | 88 | 28.41 | 5.74 | 1074 | 378205 | 20 | 169 | 127 | 0 |
| statics_off | 14.36 | 0.01 | -11.08 | 56 | 18.71 | 4.20 | 264 | 244075 | 17 | 255 | 937 | 0 |
| occlusion_off | 25.47 | 0.02 | 0.02 | 100 | 31.73 | 6.10 | 1201 | 443229 | 21 | 368 | 0 | 0 |
| actors_off | 24.84 | 0.05 | -0.61 | 98 | 31.08 | 6.07 | 1178 | 428126 | 17 | 347 | 23 | 0 |
| lod_off | 21.54 | 0.01 | -3.91 | 85 | 27.85 | 6.14 | 1176 | 288433 | 20 | 344 | 25 | 0 |
| treelod_off | 23.94 | 0.04 | -1.50 | 94 | 30.25 | 6.13 | 1134 | 438147 | 20 | 367 | 67 | 0 |
| grass_off | 25.47 | 0.03 | 0.02 | 100 | 31.84 | 6.21 | 1199 | 443175 | 20 | 366 | 2 | 0 |
| water_off | 25.26 | 0.01 | -0.19 | 99 | 31.66 | 6.22 | 1188 | 442135 | 19 | 367 | 13 | 0 |
| sky_off | 24.72 | 0.04 | -0.73 | 97 | 31.05 | 6.17 | 1200 | 441885 | 20 | 366 | 1 | 0 |
| blended_off | 25.23 | 0.03 | -0.21 | 99 | 31.52 | 6.12 | 1189 | 440549 | 17 | 354 | 12 | 0 |
| discard_off | 17.55 | 0.01 | -7.90 | 69 | 22.89 | 5.17 | 729 | 352217 | 15 | 326 | 472 | 0 |
| tex_tiny | 24.23 | 0.04 | -1.22 | 95 | 30.58 | 6.19 | 1201 | 443229 | 21 | 5 | 0 | 0 |
| tex_lod_bias | 24.50 | 0.01 | -0.95 | 96 | 30.82 | 6.17 | 1201 | 443229 | 21 | 368 | 0 | 0 |
| depth_store | 25.71 | 0.02 | 0.26 | 101 | 32.05 | 6.19 | 1201 | 443229 | 21 | 368 | 0 | 32640 |
| no_point_lights | 25.45 | 0.04 | 0.00 | 100 | 31.76 | 6.17 | 1201 | 443229 | 21 | 368 | 0 | 0 |
| no_point_lights_unlit | 20.37 | 0.01 | -5.08 | 80 | 26.32 | 5.80 | 1201 | 443229 | 21 | 127 | 0 | 0 |
| flat_no_blend | 16.52 | 0.00 | -8.93 | 65 | 21.96 | 5.30 | 1189 | 440549 | 17 | 0 | 12 | 0 |
| pl_framewide | 25.45 | 0.03 | 0.00 | 100 | 31.75 | 6.17 | 1201 | 443229 | 21 | 368 | 0 | 0 |
| terrain_rowmajor | 25.90 | 0.01 | 0.45 | 102 | 32.21 | 6.16 | 1201 | 443229 | 21 | 368 | 0 | 0 |
| mesh_lod_off | 28.27 | 0.01 | 2.82 | 111 | 33.26 | 4.83 | 1203 | 571216 | 21 | 368 | 0 | 0 |
| baseline_end | 25.48 | 0.01 | 0.03 | 100 | 31.68 | 6.06 | 1201 | 443229 | 21 | 368 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (4%)
- fragment shading (baseline - flat_frag): 8.77 ms (34%); vertex + raster + HSR floor 16.68 ms
- pixel-proportional work from the 1/4-area viewport: 6.10 ms (24%), rest 19.35 ms
- vertex-bound floor (flat_half_res - clear_only): 15.12 ms
- terrain: +2.95 ms (+12%) [terrain_off]
- full-detail statics: +11.08 ms (+44%) [statics_off]
- actors: +0.61 ms (+2%) [actors_off]
- object LOD: +3.91 ms (+15%) [lod_off]
- tree LOD cards: +1.50 ms (+6%) [treelod_off]
- grass: -0.02 ms (-0%) [grass_off]
- water: +0.19 ms (+1%) [water_off]
- sky + clouds: +0.73 ms (+3%) [sky_off]
- blended (effects): +0.21 ms (+1%) [blended_off]
- all alpha-tested draws: +7.90 ms (+31%) [discard_off]
- discard instruction (vs opaque): +5.45 ms (+21%) [no_discard]
- lighting/fog/grade in lit fragment programs: +5.10 ms (+20%) [unlit_frag]
- normal mapping: +2.16 ms (+9%) [no_normalmap]
- specular: +0.62 ms (+2%) [no_specular]
- terrain layers 2-5: +2.37 ms (+9%) [terrain_1layer]
- texture fetch bandwidth: +1.22 ms (+5%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.95 ms (+4%) [tex_lod_bias]
- point lights (T-P3): -0.00 ms (-0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +5.08 ms (+20%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +8.93 ms (+35%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.00 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.45 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +2.82 ms saved (+11%) [mesh_lod_off]
- run-1 timing method vs clean: 27.04 vs 25.45 ms (+1.59 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.03 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_inn

Pose [-285, -168, 118] yaw -60.0 pitch -5.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 79863/81920 KB, main 23782/32768 KB; textures 717 (no mips 0, in main 103), meshes in main 43.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 17.09 | 0.05 | 0.00 | 100 | 19.89 | 2.64 | 438 | 110654 | 26 | 215 | 0 | 0 |
| baseline_run1 | 30.58 | 0.05 | 13.49 | 179 | 33.33 | 2.61 | 438 | 110654 | 26 | 215 | 0 | 0 |
| clear_only | 1.05 | 0.00 | -16.04 | 6 | 2.65 | 1.44 | 0 | 0 | 2 | 0 | 438 | 0 |
| flat_frag | 7.66 | 0.01 | -9.43 | 45 | 10.14 | 2.34 | 438 | 110654 | 26 | 0 | 0 | 0 |
| half_res_viewport | 11.30 | 0.02 | -5.79 | 66 | 14.10 | 2.64 | 438 | 110654 | 26 | 215 | 0 | 0 |
| flat_half_res | 7.15 | 0.01 | -9.94 | 42 | 9.63 | 2.34 | 438 | 110654 | 26 | 0 | 0 | 0 |
| no_discard | 14.20 | 0.01 | -2.89 | 83 | 16.99 | 2.66 | 438 | 110654 | 26 | 215 | 0 | 0 |
| unlit_frag | 9.02 | 0.00 | -8.07 | 53 | 11.74 | 2.57 | 438 | 110654 | 26 | 125 | 0 | 0 |
| no_normalmap | 9.31 | 0.01 | -7.78 | 54 | 12.00 | 2.54 | 438 | 110654 | 25 | 125 | 0 | 0 |
| no_specular | 16.96 | 0.01 | -0.13 | 99 | 19.74 | 2.64 | 438 | 110654 | 25 | 215 | 0 | 0 |
| terrain_1layer | 17.10 | 0.00 | 0.01 | 100 | 19.97 | 2.69 | 438 | 110654 | 26 | 215 | 0 | 0 |
| terrain_off | 17.09 | 0.02 | -0.00 | 100 | 19.89 | 2.65 | 438 | 110654 | 26 | 215 | 0 | 0 |
| statics_off | 6.10 | 0.02 | -10.99 | 36 | 7.99 | 1.75 | 77 | 34344 | 18 | 59 | 361 | 0 |
| occlusion_off | 17.10 | 0.01 | 0.01 | 100 | 19.87 | 2.62 | 438 | 110654 | 26 | 215 | 0 | 0 |
| actors_off | 15.39 | 0.01 | -1.70 | 90 | 17.98 | 2.45 | 378 | 77542 | 20 | 170 | 60 | 0 |
| lod_off | 17.07 | 0.01 | -0.02 | 100 | 19.90 | 2.67 | 438 | 110654 | 26 | 215 | 0 | 0 |
| treelod_off | 17.09 | 0.02 | -0.00 | 100 | 19.89 | 2.66 | 438 | 110654 | 26 | 215 | 0 | 0 |
| grass_off | 17.09 | 0.00 | 0.00 | 100 | 19.92 | 2.66 | 438 | 110654 | 26 | 215 | 0 | 0 |
| water_off | 17.09 | 0.02 | 0.00 | 100 | 19.92 | 2.67 | 438 | 110654 | 26 | 215 | 0 | 0 |
| sky_off | 17.08 | 0.02 | -0.01 | 100 | 19.95 | 2.70 | 438 | 110654 | 26 | 215 | 0 | 0 |
| blended_off | 15.98 | 0.01 | -1.11 | 94 | 18.66 | 2.52 | 401 | 105558 | 12 | 177 | 37 | 0 |
| discard_off | 15.49 | 0.01 | -1.59 | 91 | 18.17 | 2.52 | 393 | 96815 | 21 | 198 | 45 | 0 |
| tex_tiny | 16.74 | 0.02 | -0.35 | 98 | 19.54 | 2.63 | 438 | 110654 | 26 | 2 | 0 | 0 |
| tex_lod_bias | 17.05 | 0.03 | -0.04 | 100 | 19.89 | 2.69 | 438 | 110654 | 26 | 215 | 0 | 0 |
| depth_store | 17.24 | 0.01 | 0.15 | 101 | 20.08 | 2.68 | 438 | 110654 | 26 | 215 | 0 | 32640 |
| no_point_lights | 12.17 | 0.02 | -4.92 | 71 | 14.72 | 2.38 | 438 | 110654 | 24 | 185 | 0 | 0 |
| no_point_lights_unlit | 7.31 | 0.01 | -9.78 | 43 | 9.68 | 2.23 | 438 | 110654 | 24 | 109 | 0 | 0 |
| flat_no_blend | 7.13 | 0.01 | -9.95 | 42 | 9.51 | 2.23 | 401 | 105558 | 12 | 0 | 37 | 0 |
| pl_framewide | 17.37 | 0.05 | 0.28 | 102 | 19.90 | 2.38 | 438 | 110654 | 23 | 183 | 0 | 0 |
| terrain_rowmajor | 17.08 | 0.02 | -0.01 | 100 | 19.89 | 2.65 | 438 | 110654 | 26 | 215 | 0 | 0 |
| mesh_lod_off | 18.24 | 0.02 | 1.16 | 107 | 20.54 | 2.16 | 438 | 152840 | 26 | 215 | 0 | 0 |
| baseline_end | 17.09 | 0.01 | 0.00 | 100 | 19.86 | 2.62 | 438 | 110654 | 26 | 215 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (6%)
- fragment shading (baseline - flat_frag): 9.43 ms (55%); vertex + raster + HSR floor 7.66 ms
- pixel-proportional work from the 1/4-area viewport: 7.72 ms (45%), rest 9.37 ms
- vertex-bound floor (flat_half_res - clear_only): 6.10 ms
- terrain: +0.00 ms (+0%) [terrain_off]
- full-detail statics: +10.99 ms (+64%) [statics_off]
- actors: +1.70 ms (+10%) [actors_off]
- object LOD: +0.02 ms (+0%) [lod_off]
- tree LOD cards: +0.00 ms (+0%) [treelod_off]
- grass: -0.00 ms (-0%) [grass_off]
- water: +0.00 ms (+0%) [water_off]
- sky + clouds: +0.01 ms (+0%) [sky_off]
- blended (effects): +1.11 ms (+6%) [blended_off]
- all alpha-tested draws: +1.59 ms (+9%) [discard_off]
- discard instruction (vs opaque): +2.89 ms (+17%) [no_discard]
- lighting/fog/grade in lit fragment programs: +8.07 ms (+47%) [unlit_frag]
- normal mapping: +7.78 ms (+46%) [no_normalmap]
- specular: +0.13 ms (+1%) [no_specular]
- terrain layers 2-5: -0.01 ms (-0%) [terrain_1layer]
- texture fetch bandwidth: +0.35 ms (+2%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.04 ms (+0%) [tex_lod_bias]
- point lights (T-P3): +4.92 ms (+29%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +9.78 ms (+57%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +9.95 ms (+58%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.28 ms saved (+2%) [pl_framewide]
- E6 terrain band index order (row-major minus band): -0.01 ms saved (-0%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +1.16 ms saved (+7%) [mesh_lod_off]
- run-1 timing method vs clean: 30.58 vs 17.09 ms (+13.49 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.00 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## Summary

| pose | baseline ms | floor ms | fragment ms | pixel-proportional ms |
|---|---:|---:|---:|---:|
| riverwood_bridge | 28.61 | 1.06 | 9.35 | 8.91 |
| whiterun_vista | 22.15 | 1.05 | 8.55 | 5.10 |
| meadow_grass | 21.84 | 1.05 | 9.15 | 7.55 |
| riverwood_overlook | 25.45 | 1.05 | 8.77 | 6.10 |
| riverwood_inn | 17.09 | 1.05 | 9.43 | 7.72 |
