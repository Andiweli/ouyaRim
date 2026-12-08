# GPU attribution matrix

Label: **HARDWARE**; build e3b7ab0; 320 rows.

Samples per row 16, warm-up 6 frames, passes 2, run time 259.5 s.

GPU time = sampled frame, sceGxmEndScene -> fragment done, median per row, then median over passes (`clean` timing: vblank 0, display queue drained, GPU idle at scene start). Scene = sceGxmBeginScene -> done (includes vertex work overlapped with CPU submission). Spread = max - min over passes.


## riverwood_bridge

Pose [21600, -45600, -3] yaw 20.0 pitch 0.0 hour 12.0, settled at frame 263. GPU memory: CDRAM 70138/81920 KB, main 8312/32768 KB; textures 438 (no mips 0, in main 0), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 27.63 | 0.01 | 0.00 | 100 | 34.42 | 6.62 | 1168 | 491378 | 38 | 657 | 0 | 0 |
| baseline_run1 | 27.63 | 0.01 | 0.00 | 100 | 34.52 | 6.71 | 1168 | 491378 | 38 | 657 | 0 | 0 |
| clear_only | 1.06 | 0.00 | -26.57 | 4 | 4.80 | 3.58 | 0 | 0 | 2 | 0 | 1168 | 0 |
| flat_frag | 18.36 | 0.07 | -9.27 | 66 | 24.17 | 5.66 | 1168 | 491378 | 34 | 0 | 0 | 0 |
| half_res_viewport | 21.15 | 0.02 | -6.48 | 77 | 27.99 | 6.69 | 1168 | 491378 | 38 | 657 | 0 | 0 |
| flat_half_res | 16.80 | 0.05 | -10.83 | 61 | 22.67 | 5.67 | 1168 | 491378 | 34 | 0 | 0 | 0 |
| no_discard | 21.07 | 0.02 | -6.56 | 76 | 27.81 | 6.62 | 1168 | 491378 | 38 | 657 | 0 | 0 |
| unlit_frag | 21.85 | 0.12 | -5.78 | 79 | 28.19 | 6.16 | 1168 | 491378 | 38 | 202 | 0 | 0 |
| no_normalmap | 22.70 | 0.06 | -4.93 | 82 | 29.35 | 6.47 | 1168 | 491378 | 37 | 585 | 0 | 0 |
| no_specular | 26.66 | 0.02 | -0.97 | 96 | 33.50 | 6.65 | 1168 | 491378 | 37 | 657 | 0 | 0 |
| terrain_1layer | 27.30 | 0.04 | -0.33 | 99 | 33.89 | 6.41 | 1168 | 491378 | 38 | 286 | 0 | 0 |
| terrain_off | 25.54 | 0.02 | -2.09 | 92 | 31.77 | 6.04 | 970 | 390002 | 37 | 270 | 198 | 0 |
| statics_off | 16.22 | 0.03 | -11.41 | 59 | 21.28 | 4.90 | 361 | 303421 | 22 | 501 | 807 | 0 |
| occlusion_off | 27.66 | 0.01 | 0.03 | 100 | 34.48 | 6.64 | 1168 | 491378 | 38 | 657 | 0 | 0 |
| actors_off | 26.14 | 0.03 | -1.49 | 95 | 32.86 | 6.54 | 1123 | 462547 | 33 | 620 | 45 | 0 |
| lod_off | 23.47 | 0.03 | -4.16 | 85 | 30.25 | 6.61 | 1135 | 335623 | 37 | 633 | 33 | 0 |
| treelod_off | 27.38 | 0.03 | -0.25 | 99 | 34.17 | 6.63 | 1145 | 488560 | 37 | 656 | 23 | 0 |
| grass_off | 27.65 | 0.01 | 0.02 | 100 | 34.59 | 6.77 | 1168 | 491378 | 38 | 657 | 0 | 0 |
| water_off | 27.50 | 0.01 | -0.13 | 100 | 34.29 | 6.65 | 1153 | 489796 | 37 | 656 | 15 | 0 |
| sky_off | 27.17 | 0.05 | -0.46 | 98 | 34.02 | 6.68 | 1167 | 490034 | 37 | 655 | 1 | 0 |
| blended_off | 26.85 | 0.03 | -0.78 | 97 | 33.50 | 6.47 | 1104 | 475556 | 18 | 571 | 64 | 0 |
| discard_off | 18.47 | 0.00 | -9.16 | 67 | 24.44 | 5.83 | 772 | 396716 | 32 | 612 | 396 | 0 |
| tex_tiny | 26.85 | 0.06 | -0.78 | 97 | 33.60 | 6.58 | 1168 | 491378 | 38 | 5 | 0 | 0 |
| tex_lod_bias | 27.41 | 0.03 | -0.22 | 99 | 34.32 | 6.71 | 1168 | 491378 | 38 | 657 | 0 | 0 |
| depth_store | 27.89 | 0.06 | 0.26 | 101 | 34.78 | 6.71 | 1168 | 491378 | 38 | 657 | 0 | 32640 |
| no_point_lights | 25.94 | 0.05 | -1.69 | 94 | 32.32 | 6.21 | 1168 | 491378 | 35 | 646 | 0 | 0 |
| no_point_lights_unlit | 21.24 | 0.04 | -6.39 | 77 | 27.11 | 5.70 | 1168 | 491378 | 35 | 195 | 0 | 0 |
| flat_no_blend | 17.61 | 0.06 | -10.02 | 64 | 23.33 | 5.53 | 1104 | 475556 | 18 | 0 | 64 | 0 |
| pl_framewide | 33.54 | 0.01 | 5.91 | 121 | 39.95 | 6.26 | 1168 | 491378 | 34 | 642 | 0 | 0 |
| terrain_rowmajor | 28.25 | 0.01 | 0.61 | 102 | 35.12 | 6.71 | 1168 | 491378 | 38 | 657 | 0 | 0 |
| mesh_lod_off | 30.48 | 0.04 | 2.85 | 110 | 36.45 | 5.78 | 1168 | 610501 | 38 | 657 | 0 | 0 |
| baseline_end | 27.66 | 0.03 | 0.03 | 100 | 34.55 | 6.73 | 1168 | 491378 | 38 | 657 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.06 ms (4%)
- fragment shading (baseline - flat_frag): 9.27 ms (34%); vertex + raster + HSR floor 18.36 ms
- pixel-proportional work from the 1/4-area viewport: 8.64 ms (31%), rest 18.99 ms
- vertex-bound floor (flat_half_res - clear_only): 15.74 ms
- terrain: +2.09 ms (+8%) [terrain_off]
- full-detail statics: +11.41 ms (+41%) [statics_off]
- actors: +1.49 ms (+5%) [actors_off]
- object LOD: +4.16 ms (+15%) [lod_off]
- tree LOD cards: +0.25 ms (+1%) [treelod_off]
- grass: -0.02 ms (-0%) [grass_off]
- water: +0.13 ms (+0%) [water_off]
- sky + clouds: +0.46 ms (+2%) [sky_off]
- blended (effects): +0.78 ms (+3%) [blended_off]
- all alpha-tested draws: +9.16 ms (+33%) [discard_off]
- discard instruction (vs opaque): +6.56 ms (+24%) [no_discard]
- lighting/fog/grade in lit fragment programs: +5.78 ms (+21%) [unlit_frag]
- normal mapping: +4.93 ms (+18%) [no_normalmap]
- specular: +0.97 ms (+4%) [no_specular]
- terrain layers 2-5: +0.33 ms (+1%) [terrain_1layer]
- texture fetch bandwidth: +0.78 ms (+3%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.22 ms (+1%) [tex_lod_bias]
- point lights (T-P3): +1.69 ms (+6%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +6.39 ms (+23%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +10.02 ms (+36%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +5.91 ms saved (+21%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.61 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +2.85 ms saved (+10%) [mesh_lod_off]
- run-1 timing method vs clean: 27.63 vs 27.63 ms (+0.00 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.03 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## whiterun_vista

Pose [24500, -30500, 1600] yaw -15.0 pitch -6.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 79341/81920 KB, main 8312/32768 KB; textures 490 (no mips 0, in main 0), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 21.88 | 0.03 | 0.00 | 100 | 25.65 | 3.57 | 668 | 376896 | 18 | 481 | 0 | 0 |
| baseline_run1 | 29.55 | 0.06 | 7.66 | 135 | 33.28 | 3.56 | 668 | 376896 | 18 | 481 | 0 | 0 |
| clear_only | 1.06 | 0.01 | -20.82 | 5 | 3.01 | 1.80 | 0 | 0 | 2 | 0 | 668 | 0 |
| flat_frag | 13.39 | 0.00 | -8.49 | 61 | 16.48 | 2.93 | 668 | 376896 | 18 | 0 | 0 | 0 |
| half_res_viewport | 18.05 | 0.06 | -3.83 | 82 | 21.80 | 3.58 | 668 | 376896 | 18 | 481 | 0 | 0 |
| flat_half_res | 13.19 | 0.05 | -8.70 | 60 | 16.29 | 2.95 | 668 | 376896 | 18 | 0 | 0 | 0 |
| no_discard | 16.84 | 0.03 | -5.04 | 77 | 20.55 | 3.55 | 668 | 376896 | 18 | 481 | 0 | 0 |
| unlit_frag | 18.32 | 0.09 | -3.56 | 84 | 21.68 | 3.20 | 668 | 376896 | 18 | 83 | 0 | 0 |
| no_normalmap | 21.24 | 0.02 | -0.64 | 97 | 24.94 | 3.52 | 668 | 376896 | 16 | 455 | 0 | 0 |
| no_specular | 21.89 | 0.01 | 0.01 | 100 | 25.61 | 3.57 | 668 | 376896 | 17 | 481 | 0 | 0 |
| terrain_1layer | 20.34 | 0.01 | -1.54 | 93 | 23.76 | 3.26 | 668 | 376896 | 18 | 118 | 0 | 0 |
| terrain_off | 16.51 | 0.07 | -5.37 | 75 | 19.54 | 2.86 | 458 | 269376 | 17 | 100 | 210 | 0 |
| statics_off | 14.88 | 0.00 | -7.00 | 68 | 17.87 | 2.83 | 300 | 247565 | 14 | 428 | 368 | 0 |
| occlusion_off | 21.93 | 0.00 | 0.05 | 100 | 25.62 | 3.54 | 668 | 376896 | 18 | 481 | 0 | 0 |
| actors_off | 21.37 | 0.05 | -0.52 | 98 | 25.02 | 3.48 | 645 | 361793 | 14 | 460 | 23 | 0 |
| lod_off | 19.24 | 0.00 | -2.64 | 88 | 22.94 | 3.52 | 648 | 258143 | 17 | 463 | 20 | 0 |
| treelod_off | 21.12 | 0.01 | -0.76 | 97 | 24.79 | 3.50 | 635 | 373692 | 17 | 480 | 33 | 0 |
| grass_off | 21.87 | 0.06 | -0.01 | 100 | 25.58 | 3.57 | 663 | 376506 | 17 | 479 | 5 | 0 |
| water_off | 21.94 | 0.05 | 0.05 | 100 | 25.67 | 3.56 | 663 | 376402 | 17 | 480 | 5 | 0 |
| sky_off | 19.93 | 0.01 | -1.96 | 91 | 23.69 | 3.58 | 667 | 375552 | 17 | 479 | 1 | 0 |
| blended_off | 21.78 | 0.03 | -0.10 | 100 | 25.50 | 3.56 | 658 | 374878 | 15 | 469 | 10 | 0 |
| discard_off | 15.48 | 0.02 | -6.41 | 71 | 18.77 | 3.15 | 477 | 315476 | 13 | 458 | 191 | 0 |
| tex_tiny | 21.18 | 0.01 | -0.70 | 97 | 24.82 | 3.46 | 668 | 376896 | 18 | 5 | 0 | 0 |
| tex_lod_bias | 21.56 | 0.10 | -0.32 | 99 | 25.31 | 3.58 | 668 | 376896 | 18 | 481 | 0 | 0 |
| depth_store | 22.16 | 0.01 | 0.28 | 101 | 25.90 | 3.59 | 668 | 376896 | 18 | 481 | 0 | 32640 |
| no_point_lights | 21.94 | 0.09 | 0.06 | 100 | 25.66 | 3.57 | 668 | 376896 | 18 | 481 | 0 | 0 |
| no_point_lights_unlit | 18.29 | 0.03 | -3.59 | 84 | 21.66 | 3.20 | 668 | 376896 | 18 | 83 | 0 | 0 |
| flat_no_blend | 13.26 | 0.00 | -8.62 | 61 | 16.34 | 2.92 | 658 | 374878 | 15 | 0 | 10 | 0 |
| pl_framewide | 21.96 | 0.01 | 0.08 | 100 | 25.69 | 3.59 | 668 | 376896 | 18 | 481 | 0 | 0 |
| terrain_rowmajor | 22.57 | 0.01 | 0.69 | 103 | 26.33 | 3.58 | 668 | 376896 | 18 | 481 | 0 | 0 |
| mesh_lod_off | 23.05 | 0.01 | 1.17 | 105 | 26.32 | 3.08 | 668 | 430520 | 18 | 481 | 0 | 0 |
| baseline_end | 21.95 | 0.04 | 0.07 | 100 | 25.61 | 3.52 | 668 | 376896 | 18 | 481 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.06 ms (5%)
- fragment shading (baseline - flat_frag): 8.49 ms (39%); vertex + raster + HSR floor 13.39 ms
- pixel-proportional work from the 1/4-area viewport: 5.11 ms (23%), rest 16.77 ms
- vertex-bound floor (flat_half_res - clear_only): 12.13 ms
- terrain: +5.37 ms (+25%) [terrain_off]
- full-detail statics: +7.00 ms (+32%) [statics_off]
- actors: +0.52 ms (+2%) [actors_off]
- object LOD: +2.64 ms (+12%) [lod_off]
- tree LOD cards: +0.76 ms (+3%) [treelod_off]
- grass: +0.01 ms (+0%) [grass_off]
- water: -0.05 ms (-0%) [water_off]
- sky + clouds: +1.96 ms (+9%) [sky_off]
- blended (effects): +0.10 ms (+0%) [blended_off]
- all alpha-tested draws: +6.41 ms (+29%) [discard_off]
- discard instruction (vs opaque): +5.04 ms (+23%) [no_discard]
- lighting/fog/grade in lit fragment programs: +3.56 ms (+16%) [unlit_frag]
- normal mapping: +0.64 ms (+3%) [no_normalmap]
- specular: -0.01 ms (-0%) [no_specular]
- terrain layers 2-5: +1.54 ms (+7%) [terrain_1layer]
- texture fetch bandwidth: +0.70 ms (+3%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.32 ms (+1%) [tex_lod_bias]
- point lights (T-P3): -0.06 ms (-0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +3.59 ms (+16%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +8.62 ms (+39%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.08 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.69 ms saved (+3%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +1.17 ms saved (+5%) [mesh_lod_off]
- run-1 timing method vs clean: 29.55 vs 21.88 ms (+7.66 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.07 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## meadow_grass

Pose [14336, -22528, -3280] yaw 0.0 pitch -8.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 81819/81920 KB, main 17000/32768 KB; textures 594 (no mips 0, in main 75), meshes in main 35.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 21.52 | 0.10 | 0.00 | 100 | 27.09 | 5.42 | 1060 | 295518 | 22 | 412 | 0 | 0 |
| baseline_run1 | 27.80 | 0.00 | 6.28 | 129 | 33.38 | 5.40 | 1060 | 295518 | 22 | 412 | 0 | 0 |
| clear_only | 1.06 | 0.01 | -20.46 | 5 | 4.10 | 2.90 | 0 | 0 | 2 | 0 | 1060 | 0 |
| flat_frag | 12.47 | 0.01 | -9.04 | 58 | 17.27 | 4.65 | 1060 | 295518 | 20 | 0 | 0 | 0 |
| half_res_viewport | 16.19 | 0.02 | -5.32 | 75 | 21.82 | 5.48 | 1060 | 295518 | 22 | 412 | 0 | 0 |
| flat_half_res | 11.67 | 0.06 | -9.84 | 54 | 16.50 | 4.65 | 1060 | 295518 | 20 | 0 | 0 | 0 |
| no_discard | 16.00 | 0.02 | -5.51 | 74 | 21.53 | 5.38 | 1060 | 295518 | 22 | 412 | 0 | 0 |
| unlit_frag | 17.05 | 0.03 | -4.47 | 79 | 22.29 | 5.09 | 1060 | 295518 | 22 | 143 | 0 | 0 |
| no_normalmap | 19.95 | 0.02 | -1.56 | 93 | 25.38 | 5.26 | 1060 | 295518 | 20 | 351 | 0 | 0 |
| no_specular | 21.00 | 0.02 | -0.52 | 98 | 26.57 | 5.42 | 1060 | 295518 | 21 | 412 | 0 | 0 |
| terrain_1layer | 19.30 | 0.01 | -2.22 | 90 | 24.71 | 5.28 | 1060 | 295518 | 22 | 213 | 0 | 0 |
| terrain_off | 18.59 | 0.10 | -2.92 | 86 | 23.79 | 5.06 | 939 | 233566 | 21 | 198 | 121 | 0 |
| statics_off | 13.84 | 0.05 | -7.68 | 64 | 17.64 | 3.65 | 212 | 188842 | 18 | 268 | 848 | 0 |
| occlusion_off | 21.53 | 0.03 | 0.01 | 100 | 27.06 | 5.38 | 1060 | 295518 | 22 | 412 | 0 | 0 |
| actors_off | 20.91 | 0.04 | -0.61 | 97 | 26.46 | 5.39 | 1035 | 276185 | 18 | 390 | 25 | 0 |
| lod_off | 18.97 | 0.04 | -2.55 | 88 | 24.52 | 5.40 | 1044 | 202750 | 21 | 394 | 16 | 0 |
| treelod_off | 20.97 | 0.05 | -0.55 | 97 | 26.54 | 5.43 | 1035 | 291800 | 21 | 411 | 25 | 0 |
| grass_off | 20.11 | 0.01 | -1.40 | 93 | 25.72 | 5.43 | 1048 | 287132 | 21 | 409 | 12 | 0 |
| water_off | 21.48 | 0.00 | -0.04 | 100 | 27.06 | 5.44 | 1053 | 294894 | 19 | 411 | 7 | 0 |
| sky_off | 20.14 | 0.01 | -1.37 | 94 | 25.79 | 5.47 | 1059 | 294174 | 21 | 410 | 1 | 0 |
| blended_off | 21.41 | 0.02 | -0.10 | 100 | 26.98 | 5.42 | 1048 | 293540 | 17 | 395 | 12 | 0 |
| discard_off | 14.79 | 0.02 | -6.73 | 69 | 19.71 | 4.75 | 736 | 242262 | 17 | 366 | 324 | 0 |
| tex_tiny | 20.31 | 0.03 | -1.21 | 94 | 25.91 | 5.44 | 1060 | 295518 | 22 | 5 | 0 | 0 |
| tex_lod_bias | 20.95 | 0.00 | -0.57 | 97 | 26.60 | 5.49 | 1060 | 295518 | 22 | 412 | 0 | 0 |
| depth_store | 21.74 | 0.09 | 0.22 | 101 | 27.38 | 5.48 | 1060 | 295518 | 22 | 412 | 0 | 32640 |
| no_point_lights | 21.53 | 0.03 | 0.02 | 100 | 27.14 | 5.47 | 1060 | 295518 | 22 | 412 | 0 | 0 |
| no_point_lights_unlit | 17.05 | 0.05 | -4.46 | 79 | 22.30 | 5.10 | 1060 | 295518 | 22 | 143 | 0 | 0 |
| flat_no_blend | 12.37 | 0.01 | -9.15 | 57 | 17.19 | 4.64 | 1048 | 293540 | 17 | 0 | 12 | 0 |
| pl_framewide | 21.51 | 0.04 | -0.00 | 100 | 27.18 | 5.47 | 1060 | 295518 | 22 | 412 | 0 | 0 |
| terrain_rowmajor | 21.89 | 0.01 | 0.37 | 102 | 27.59 | 5.50 | 1060 | 295518 | 22 | 412 | 0 | 0 |
| mesh_lod_off | 24.41 | 0.04 | 2.90 | 113 | 29.06 | 4.45 | 1064 | 426209 | 22 | 413 | 0 | 0 |
| baseline_end | 21.51 | 0.03 | -0.01 | 100 | 27.19 | 5.52 | 1060 | 295518 | 22 | 412 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.06 ms (5%)
- fragment shading (baseline - flat_frag): 9.04 ms (42%); vertex + raster + HSR floor 12.47 ms
- pixel-proportional work from the 1/4-area viewport: 7.10 ms (33%), rest 14.42 ms
- vertex-bound floor (flat_half_res - clear_only): 10.62 ms
- terrain: +2.92 ms (+14%) [terrain_off]
- full-detail statics: +7.68 ms (+36%) [statics_off]
- actors: +0.61 ms (+3%) [actors_off]
- object LOD: +2.55 ms (+12%) [lod_off]
- tree LOD cards: +0.55 ms (+3%) [treelod_off]
- grass: +1.40 ms (+7%) [grass_off]
- water: +0.04 ms (+0%) [water_off]
- sky + clouds: +1.37 ms (+6%) [sky_off]
- blended (effects): +0.10 ms (+0%) [blended_off]
- all alpha-tested draws: +6.73 ms (+31%) [discard_off]
- discard instruction (vs opaque): +5.51 ms (+26%) [no_discard]
- lighting/fog/grade in lit fragment programs: +4.47 ms (+21%) [unlit_frag]
- normal mapping: +1.56 ms (+7%) [no_normalmap]
- specular: +0.52 ms (+2%) [no_specular]
- terrain layers 2-5: +2.22 ms (+10%) [terrain_1layer]
- texture fetch bandwidth: +1.21 ms (+6%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.57 ms (+3%) [tex_lod_bias]
- point lights (T-P3): -0.02 ms (-0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +4.46 ms (+21%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +9.15 ms (+43%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): -0.00 ms saved (-0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.37 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +2.90 ms saved (+13%) [mesh_lod_off]
- run-1 timing method vs clean: 27.80 vs 21.52 ms (+6.28 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.01 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_overlook

Pose [17500, -53500, 4600] yaw 30.0 pitch -15.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 81383/81920 KB, main 18791/32768 KB; textures 602 (no mips 0, in main 78), meshes in main 42.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 24.38 | 0.00 | 0.00 | 100 | 30.72 | 6.18 | 1201 | 402467 | 21 | 373 | 0 | 0 |
| baseline_run1 | 26.94 | 0.04 | 2.56 | 110 | 33.34 | 6.22 | 1201 | 402467 | 21 | 373 | 0 | 0 |
| clear_only | 1.06 | 0.00 | -23.33 | 4 | 4.65 | 3.43 | 0 | 0 | 2 | 0 | 1201 | 0 |
| flat_frag | 15.76 | 0.03 | -8.63 | 65 | 21.35 | 5.43 | 1201 | 402467 | 21 | 0 | 0 | 0 |
| half_res_viewport | 20.02 | 0.06 | -4.36 | 82 | 26.45 | 6.29 | 1201 | 402467 | 21 | 373 | 0 | 0 |
| flat_half_res | 15.35 | 0.03 | -9.03 | 63 | 20.95 | 5.44 | 1201 | 402467 | 21 | 0 | 0 | 0 |
| no_discard | 19.05 | 0.01 | -5.34 | 78 | 25.37 | 6.17 | 1201 | 402467 | 21 | 373 | 0 | 0 |
| unlit_frag | 19.38 | 0.01 | -5.00 | 79 | 25.44 | 5.90 | 1201 | 402467 | 21 | 126 | 0 | 0 |
| no_normalmap | 22.46 | 0.03 | -1.92 | 92 | 28.73 | 6.11 | 1201 | 402467 | 19 | 326 | 0 | 0 |
| no_specular | 23.80 | 0.04 | -0.59 | 98 | 30.15 | 6.20 | 1201 | 402467 | 20 | 373 | 0 | 0 |
| terrain_1layer | 22.01 | 0.03 | -2.37 | 90 | 28.27 | 6.10 | 1201 | 402467 | 21 | 185 | 0 | 0 |
| terrain_off | 21.48 | 0.00 | -2.90 | 88 | 27.46 | 5.83 | 1074 | 337443 | 20 | 169 | 127 | 0 |
| statics_off | 14.37 | 0.04 | -10.02 | 59 | 18.85 | 4.33 | 264 | 244075 | 17 | 260 | 937 | 0 |
| occlusion_off | 24.40 | 0.03 | 0.01 | 100 | 30.75 | 6.17 | 1201 | 402467 | 21 | 373 | 0 | 0 |
| actors_off | 23.87 | 0.01 | -0.51 | 98 | 30.22 | 6.18 | 1178 | 387364 | 17 | 352 | 23 | 0 |
| lod_off | 20.50 | 0.02 | -3.89 | 84 | 26.86 | 6.19 | 1176 | 247671 | 20 | 349 | 25 | 0 |
| treelod_off | 22.93 | 0.02 | -1.45 | 94 | 29.26 | 6.17 | 1134 | 397385 | 20 | 372 | 67 | 0 |
| grass_off | 24.41 | 0.03 | 0.03 | 100 | 30.83 | 6.27 | 1199 | 402413 | 20 | 371 | 2 | 0 |
| water_off | 24.20 | 0.00 | -0.19 | 99 | 30.62 | 6.26 | 1188 | 401373 | 19 | 372 | 13 | 0 |
| sky_off | 23.68 | 0.01 | -0.70 | 97 | 30.14 | 6.31 | 1200 | 401123 | 20 | 371 | 1 | 0 |
| blended_off | 24.16 | 0.04 | -0.23 | 99 | 30.56 | 6.23 | 1189 | 399787 | 17 | 359 | 12 | 0 |
| discard_off | 16.80 | 0.01 | -7.58 | 69 | 22.30 | 5.33 | 729 | 323886 | 15 | 331 | 472 | 0 |
| tex_tiny | 23.19 | 0.01 | -1.19 | 95 | 29.64 | 6.29 | 1201 | 402467 | 21 | 5 | 0 | 0 |
| tex_lod_bias | 23.45 | 0.04 | -0.94 | 96 | 30.00 | 6.40 | 1201 | 402467 | 21 | 373 | 0 | 0 |
| depth_store | 24.65 | 0.01 | 0.26 | 101 | 31.15 | 6.33 | 1201 | 402467 | 21 | 373 | 0 | 32640 |
| no_point_lights | 24.40 | 0.01 | 0.02 | 100 | 30.87 | 6.29 | 1201 | 402467 | 21 | 373 | 0 | 0 |
| no_point_lights_unlit | 19.39 | 0.01 | -4.99 | 80 | 25.43 | 5.89 | 1201 | 402467 | 21 | 126 | 0 | 0 |
| flat_no_blend | 15.57 | 0.01 | -8.81 | 64 | 21.17 | 5.44 | 1189 | 399787 | 17 | 0 | 12 | 0 |
| pl_framewide | 24.40 | 0.03 | 0.02 | 100 | 30.86 | 6.28 | 1201 | 402467 | 21 | 373 | 0 | 0 |
| terrain_rowmajor | 24.81 | 0.01 | 0.43 | 102 | 31.27 | 6.31 | 1201 | 402467 | 21 | 373 | 0 | 0 |
| mesh_lod_off | 28.42 | 0.07 | 4.03 | 117 | 33.42 | 4.83 | 1203 | 571216 | 21 | 373 | 0 | 0 |
| baseline_end | 24.41 | 0.05 | 0.02 | 100 | 30.72 | 6.17 | 1201 | 402467 | 21 | 373 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.06 ms (4%)
- fragment shading (baseline - flat_frag): 8.63 ms (35%); vertex + raster + HSR floor 15.76 ms
- pixel-proportional work from the 1/4-area viewport: 5.81 ms (24%), rest 18.57 ms
- vertex-bound floor (flat_half_res - clear_only): 14.29 ms
- terrain: +2.90 ms (+12%) [terrain_off]
- full-detail statics: +10.02 ms (+41%) [statics_off]
- actors: +0.51 ms (+2%) [actors_off]
- object LOD: +3.89 ms (+16%) [lod_off]
- tree LOD cards: +1.45 ms (+6%) [treelod_off]
- grass: -0.03 ms (-0%) [grass_off]
- water: +0.19 ms (+1%) [water_off]
- sky + clouds: +0.70 ms (+3%) [sky_off]
- blended (effects): +0.23 ms (+1%) [blended_off]
- all alpha-tested draws: +7.58 ms (+31%) [discard_off]
- discard instruction (vs opaque): +5.34 ms (+22%) [no_discard]
- lighting/fog/grade in lit fragment programs: +5.00 ms (+21%) [unlit_frag]
- normal mapping: +1.92 ms (+8%) [no_normalmap]
- specular: +0.59 ms (+2%) [no_specular]
- terrain layers 2-5: +2.37 ms (+10%) [terrain_1layer]
- texture fetch bandwidth: +1.19 ms (+5%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.94 ms (+4%) [tex_lod_bias]
- point lights (T-P3): -0.02 ms (-0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +4.99 ms (+20%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +8.81 ms (+36%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.02 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.43 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +4.03 ms saved (+17%) [mesh_lod_off]
- run-1 timing method vs clean: 26.94 vs 24.38 ms (+2.56 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.02 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_inn

Pose [-285, -168, 118] yaw -60.0 pitch -5.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 79809/81920 KB, main 23772/32768 KB; textures 714 (no mips 0, in main 100), meshes in main 56.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 16.76 | 0.06 | 0.00 | 100 | 19.54 | 2.65 | 438 | 99352 | 26 | 215 | 0 | 0 |
| baseline_run1 | 30.59 | 0.06 | 13.82 | 182 | 33.38 | 2.63 | 438 | 99352 | 26 | 215 | 0 | 0 |
| clear_only | 1.06 | 0.01 | -15.70 | 6 | 2.67 | 1.46 | 0 | 0 | 2 | 0 | 438 | 0 |
| flat_frag | 7.37 | 0.00 | -9.39 | 44 | 9.87 | 2.36 | 438 | 99352 | 26 | 0 | 0 | 0 |
| half_res_viewport | 10.98 | 0.01 | -5.78 | 66 | 13.83 | 2.68 | 438 | 99352 | 26 | 215 | 0 | 0 |
| flat_half_res | 6.89 | 0.01 | -9.87 | 41 | 9.39 | 2.36 | 438 | 99352 | 26 | 0 | 0 | 0 |
| no_discard | 13.88 | 0.00 | -2.88 | 83 | 16.69 | 2.66 | 438 | 99352 | 26 | 215 | 0 | 0 |
| unlit_frag | 8.71 | 0.01 | -8.06 | 52 | 11.41 | 2.56 | 438 | 99352 | 26 | 125 | 0 | 0 |
| no_normalmap | 9.03 | 0.01 | -7.74 | 54 | 11.73 | 2.57 | 438 | 99352 | 25 | 125 | 0 | 0 |
| no_specular | 16.65 | 0.02 | -0.11 | 99 | 19.46 | 2.65 | 438 | 99352 | 25 | 215 | 0 | 0 |
| terrain_1layer | 16.77 | 0.03 | 0.01 | 100 | 19.59 | 2.68 | 438 | 99352 | 26 | 215 | 0 | 0 |
| terrain_off | 16.75 | 0.03 | -0.01 | 100 | 19.59 | 2.69 | 438 | 99352 | 26 | 215 | 0 | 0 |
| statics_off | 6.03 | 0.03 | -10.73 | 36 | 7.96 | 1.78 | 77 | 34344 | 18 | 59 | 361 | 0 |
| occlusion_off | 16.73 | 0.01 | -0.03 | 100 | 19.51 | 2.64 | 438 | 99352 | 26 | 215 | 0 | 0 |
| actors_off | 15.13 | 0.00 | -1.63 | 90 | 17.73 | 2.44 | 378 | 66240 | 20 | 170 | 60 | 0 |
| lod_off | 16.72 | 0.02 | -0.04 | 100 | 19.59 | 2.71 | 438 | 99352 | 26 | 215 | 0 | 0 |
| treelod_off | 16.73 | 0.05 | -0.03 | 100 | 19.57 | 2.69 | 438 | 99352 | 26 | 215 | 0 | 0 |
| grass_off | 16.75 | 0.02 | -0.01 | 100 | 19.61 | 2.69 | 438 | 99352 | 26 | 215 | 0 | 0 |
| water_off | 16.74 | 0.04 | -0.02 | 100 | 19.60 | 2.69 | 438 | 99352 | 26 | 215 | 0 | 0 |
| sky_off | 16.74 | 0.01 | -0.02 | 100 | 19.59 | 2.70 | 438 | 99352 | 26 | 215 | 0 | 0 |
| blended_off | 15.60 | 0.03 | -1.17 | 93 | 18.28 | 2.53 | 401 | 94256 | 12 | 177 | 37 | 0 |
| discard_off | 15.23 | 0.02 | -1.53 | 91 | 17.93 | 2.54 | 393 | 87380 | 21 | 198 | 45 | 0 |
| tex_tiny | 16.36 | 0.02 | -0.41 | 98 | 19.14 | 2.64 | 438 | 99352 | 26 | 2 | 0 | 0 |
| tex_lod_bias | 16.71 | 0.00 | -0.05 | 100 | 19.55 | 2.69 | 438 | 99352 | 26 | 215 | 0 | 0 |
| depth_store | 16.91 | 0.01 | 0.15 | 101 | 19.75 | 2.69 | 438 | 99352 | 26 | 215 | 0 | 32640 |
| no_point_lights | 11.98 | 0.02 | -4.78 | 72 | 14.53 | 2.39 | 438 | 99352 | 24 | 185 | 0 | 0 |
| no_point_lights_unlit | 7.07 | 0.01 | -9.69 | 42 | 9.48 | 2.26 | 438 | 99352 | 24 | 109 | 0 | 0 |
| flat_no_blend | 6.81 | 0.01 | -9.95 | 41 | 9.19 | 2.23 | 401 | 94256 | 12 | 0 | 37 | 0 |
| pl_framewide | 17.11 | 0.04 | 0.35 | 102 | 19.64 | 2.38 | 438 | 99352 | 23 | 183 | 0 | 0 |
| terrain_rowmajor | 16.73 | 0.01 | -0.04 | 100 | 19.58 | 2.69 | 438 | 99352 | 26 | 215 | 0 | 0 |
| mesh_lod_off | 18.16 | 0.03 | 1.40 | 108 | 20.49 | 2.16 | 438 | 152840 | 26 | 215 | 0 | 0 |
| baseline_end | 16.74 | 0.00 | -0.02 | 100 | 19.57 | 2.66 | 438 | 99352 | 26 | 215 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.06 ms (6%)
- fragment shading (baseline - flat_frag): 9.39 ms (56%); vertex + raster + HSR floor 7.37 ms
- pixel-proportional work from the 1/4-area viewport: 7.71 ms (46%), rest 9.05 ms
- vertex-bound floor (flat_half_res - clear_only): 5.83 ms
- terrain: +0.01 ms (+0%) [terrain_off]
- full-detail statics: +10.73 ms (+64%) [statics_off]
- actors: +1.63 ms (+10%) [actors_off]
- object LOD: +0.04 ms (+0%) [lod_off]
- tree LOD cards: +0.03 ms (+0%) [treelod_off]
- grass: +0.01 ms (+0%) [grass_off]
- water: +0.02 ms (+0%) [water_off]
- sky + clouds: +0.02 ms (+0%) [sky_off]
- blended (effects): +1.17 ms (+7%) [blended_off]
- all alpha-tested draws: +1.53 ms (+9%) [discard_off]
- discard instruction (vs opaque): +2.88 ms (+17%) [no_discard]
- lighting/fog/grade in lit fragment programs: +8.06 ms (+48%) [unlit_frag]
- normal mapping: +7.74 ms (+46%) [no_normalmap]
- specular: +0.11 ms (+1%) [no_specular]
- terrain layers 2-5: -0.01 ms (-0%) [terrain_1layer]
- texture fetch bandwidth: +0.41 ms (+2%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.05 ms (+0%) [tex_lod_bias]
- point lights (T-P3): +4.78 ms (+28%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +9.69 ms (+58%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +9.95 ms (+59%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.35 ms saved (+2%) [pl_framewide]
- E6 terrain band index order (row-major minus band): -0.04 ms saved (-0%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +1.40 ms saved (+8%) [mesh_lod_off]
- run-1 timing method vs clean: 30.59 vs 16.76 ms (+13.82 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.02 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## Summary

| pose | baseline ms | floor ms | fragment ms | pixel-proportional ms |
|---|---:|---:|---:|---:|
| riverwood_bridge | 27.63 | 1.06 | 9.27 | 8.64 |
| whiterun_vista | 21.88 | 1.06 | 8.49 | 5.11 |
| meadow_grass | 21.52 | 1.06 | 9.04 | 7.10 |
| riverwood_overlook | 24.38 | 1.06 | 8.63 | 5.81 |
| riverwood_inn | 16.76 | 1.06 | 9.39 | 7.71 |
