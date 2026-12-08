# GPU attribution matrix

Label: **HARDWARE**; build 1041b0b; 320 rows.

Samples per row 16, warm-up 6 frames, passes 2, run time 258.2 s.

GPU time = sampled frame, sceGxmEndScene -> fragment done, median per row, then median over passes (`clean` timing: vblank 0, display queue drained, GPU idle at scene start). Scene = sceGxmBeginScene -> done (includes vertex work overlapped with CPU submission). Spread = max - min over passes.


## riverwood_bridge

Pose [21600, -45600, -3] yaw 20.0 pitch 0.0 hour 12.0, settled at frame 165. GPU memory: CDRAM 74174/81920 KB, main 24731/32768 KB; textures 519 (no mips 0, in main 49), meshes in main 35.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 28.61 | 0.04 | 0.00 | 100 | 35.45 | 6.65 | 1176 | 522707 | 38 | 664 | 0 | 0 |
| baseline_run1 | 28.60 | 0.06 | -0.01 | 100 | 35.50 | 6.74 | 1176 | 522707 | 38 | 664 | 0 | 0 |
| clear_only | 1.05 | 0.00 | -27.55 | 4 | 4.82 | 3.62 | 0 | 0 | 2 | 0 | 1176 | 0 |
| flat_frag | 19.38 | 0.03 | -9.23 | 68 | 25.35 | 5.82 | 1176 | 522707 | 34 | 0 | 0 | 0 |
| half_res_viewport | 22.49 | 0.02 | -6.11 | 79 | 29.44 | 6.82 | 1176 | 522707 | 38 | 664 | 0 | 0 |
| flat_half_res | 17.62 | 0.02 | -10.98 | 62 | 23.62 | 5.81 | 1176 | 522707 | 34 | 0 | 0 | 0 |
| no_discard | 21.94 | 0.01 | -6.66 | 77 | 28.79 | 6.69 | 1176 | 522707 | 38 | 664 | 0 | 0 |
| unlit_frag | 22.92 | 0.06 | -5.69 | 80 | 29.38 | 6.28 | 1176 | 522707 | 38 | 211 | 0 | 0 |
| no_normalmap | 23.63 | 0.16 | -4.98 | 83 | 30.43 | 6.61 | 1176 | 522707 | 37 | 592 | 0 | 0 |
| no_specular | 27.54 | 0.03 | -1.07 | 96 | 34.47 | 6.73 | 1176 | 522707 | 37 | 664 | 0 | 0 |
| terrain_1layer | 28.27 | 0.04 | -0.34 | 99 | 34.96 | 6.51 | 1176 | 522707 | 38 | 295 | 0 | 0 |
| terrain_off | 26.37 | 0.04 | -2.23 | 92 | 32.65 | 6.09 | 978 | 421331 | 37 | 272 | 198 | 0 |
| statics_off | 16.36 | 0.01 | -12.24 | 57 | 21.53 | 5.02 | 369 | 305017 | 22 | 508 | 807 | 0 |
| occlusion_off | 28.58 | 0.09 | -0.02 | 100 | 35.45 | 6.68 | 1176 | 522707 | 38 | 664 | 0 | 0 |
| actors_off | 27.03 | 0.06 | -1.57 | 94 | 33.81 | 6.62 | 1131 | 493876 | 33 | 627 | 45 | 0 |
| lod_off | 24.45 | 0.02 | -4.15 | 85 | 31.32 | 6.70 | 1143 | 366952 | 37 | 640 | 33 | 0 |
| treelod_off | 28.38 | 0.03 | -0.22 | 99 | 35.28 | 6.74 | 1147 | 518549 | 37 | 663 | 29 | 0 |
| grass_off | 28.56 | 0.03 | -0.05 | 100 | 35.55 | 6.81 | 1176 | 522707 | 38 | 664 | 0 | 0 |
| water_off | 28.38 | 0.05 | -0.22 | 99 | 35.29 | 6.76 | 1159 | 520869 | 37 | 661 | 17 | 0 |
| sky_off | 28.02 | 0.03 | -0.58 | 98 | 35.01 | 6.79 | 1175 | 521363 | 37 | 662 | 1 | 0 |
| blended_off | 27.76 | 0.02 | -0.84 | 97 | 34.60 | 6.64 | 1112 | 506885 | 18 | 578 | 64 | 0 |
| discard_off | 18.95 | 0.00 | -9.66 | 66 | 25.07 | 5.95 | 774 | 415334 | 32 | 619 | 402 | 0 |
| tex_tiny | 27.80 | 0.00 | -0.81 | 97 | 34.65 | 6.68 | 1176 | 522707 | 38 | 5 | 0 | 0 |
| tex_lod_bias | 28.37 | 0.04 | -0.24 | 99 | 35.36 | 6.83 | 1176 | 522707 | 38 | 664 | 0 | 0 |
| depth_store | 28.83 | 0.02 | 0.22 | 101 | 35.84 | 6.82 | 1176 | 522707 | 38 | 664 | 0 | 32640 |
| no_point_lights | 26.88 | 0.01 | -1.73 | 94 | 33.32 | 6.27 | 1176 | 522707 | 35 | 653 | 0 | 0 |
| no_point_lights_unlit | 22.20 | 0.03 | -6.41 | 78 | 28.08 | 5.72 | 1176 | 522707 | 35 | 204 | 0 | 0 |
| flat_no_blend | 18.63 | 0.02 | -9.97 | 65 | 24.45 | 5.63 | 1112 | 506885 | 18 | 0 | 64 | 0 |
| pl_framewide | 34.85 | 0.04 | 6.25 | 122 | 41.34 | 6.34 | 1176 | 522707 | 34 | 649 | 0 | 0 |
| terrain_rowmajor | 29.23 | 0.01 | 0.63 | 102 | 36.23 | 6.81 | 1176 | 522707 | 38 | 664 | 0 | 0 |
| mesh_lod_off | 31.24 | 0.02 | 2.64 | 109 | 37.28 | 5.86 | 1176 | 612097 | 38 | 664 | 0 | 0 |
| baseline_end | 28.58 | 0.04 | -0.02 | 100 | 35.42 | 6.62 | 1176 | 522707 | 38 | 664 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (4%)
- fragment shading (baseline - flat_frag): 9.23 ms (32%); vertex + raster + HSR floor 19.38 ms
- pixel-proportional work from the 1/4-area viewport: 8.15 ms (28%), rest 20.46 ms
- vertex-bound floor (flat_half_res - clear_only): 16.57 ms
- terrain: +2.23 ms (+8%) [terrain_off]
- full-detail statics: +12.24 ms (+43%) [statics_off]
- actors: +1.57 ms (+6%) [actors_off]
- object LOD: +4.15 ms (+15%) [lod_off]
- tree LOD cards: +0.22 ms (+1%) [treelod_off]
- grass: +0.05 ms (+0%) [grass_off]
- water: +0.22 ms (+1%) [water_off]
- sky + clouds: +0.58 ms (+2%) [sky_off]
- blended (effects): +0.84 ms (+3%) [blended_off]
- all alpha-tested draws: +9.66 ms (+34%) [discard_off]
- discard instruction (vs opaque): +6.66 ms (+23%) [no_discard]
- lighting/fog/grade in lit fragment programs: +5.69 ms (+20%) [unlit_frag]
- normal mapping: +4.98 ms (+17%) [no_normalmap]
- specular: +1.07 ms (+4%) [no_specular]
- terrain layers 2-5: +0.34 ms (+1%) [terrain_1layer]
- texture fetch bandwidth: +0.81 ms (+3%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.24 ms (+1%) [tex_lod_bias]
- point lights (T-P3): +1.73 ms (+6%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +6.41 ms (+22%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +9.97 ms (+35%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +6.25 ms saved (+22%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.63 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +2.64 ms saved (+9%) [mesh_lod_off]
- run-1 timing method vs clean: 28.60 vs 28.61 ms (-0.01 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.02 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## whiterun_vista

Pose [24500, -30500, 1600] yaw -15.0 pitch -6.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 74332/81920 KB, main 24731/32768 KB; textures 519 (no mips 0, in main 49), meshes in main 35.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 22.19 | 0.03 | 0.00 | 100 | 25.89 | 3.55 | 667 | 389307 | 18 | 481 | 0 | 0 |
| baseline_run1 | 29.63 | 0.07 | 7.44 | 134 | 33.31 | 3.52 | 667 | 389307 | 18 | 481 | 0 | 0 |
| clear_only | 1.05 | 0.01 | -21.14 | 5 | 2.99 | 1.79 | 0 | 0 | 2 | 0 | 667 | 0 |
| flat_frag | 13.67 | 0.02 | -8.52 | 62 | 16.83 | 3.02 | 667 | 389307 | 18 | 0 | 0 | 0 |
| half_res_viewport | 18.08 | 0.00 | -4.11 | 81 | 21.90 | 3.65 | 667 | 389307 | 18 | 481 | 0 | 0 |
| flat_half_res | 13.53 | 0.02 | -8.66 | 61 | 16.69 | 3.01 | 667 | 389307 | 18 | 0 | 0 | 0 |
| no_discard | 17.10 | 0.00 | -5.09 | 77 | 20.87 | 3.59 | 667 | 389307 | 18 | 481 | 0 | 0 |
| unlit_frag | 18.57 | 0.10 | -3.62 | 84 | 22.01 | 3.26 | 667 | 389307 | 18 | 85 | 0 | 0 |
| no_normalmap | 21.48 | 0.03 | -0.71 | 97 | 25.20 | 3.55 | 667 | 389307 | 16 | 455 | 0 | 0 |
| no_specular | 22.15 | 0.02 | -0.04 | 100 | 25.94 | 3.62 | 667 | 389307 | 17 | 481 | 0 | 0 |
| terrain_1layer | 20.65 | 0.00 | -1.54 | 93 | 24.12 | 3.32 | 667 | 389307 | 18 | 120 | 0 | 0 |
| terrain_off | 16.82 | 0.02 | -5.37 | 76 | 19.84 | 2.85 | 457 | 281787 | 17 | 100 | 210 | 0 |
| statics_off | 14.89 | 0.03 | -7.30 | 67 | 17.92 | 2.88 | 299 | 247004 | 14 | 428 | 368 | 0 |
| occlusion_off | 22.20 | 0.02 | 0.01 | 100 | 25.88 | 3.53 | 667 | 389307 | 18 | 481 | 0 | 0 |
| actors_off | 21.66 | 0.03 | -0.53 | 98 | 25.34 | 3.54 | 644 | 374204 | 14 | 460 | 23 | 0 |
| lod_off | 19.57 | 0.02 | -2.62 | 88 | 23.28 | 3.56 | 647 | 270554 | 17 | 463 | 20 | 0 |
| treelod_off | 21.47 | 0.01 | -0.72 | 97 | 25.16 | 3.54 | 634 | 386103 | 17 | 480 | 33 | 0 |
| grass_off | 22.17 | 0.03 | -0.02 | 100 | 25.95 | 3.62 | 662 | 388917 | 17 | 479 | 5 | 0 |
| water_off | 22.18 | 0.04 | -0.02 | 100 | 25.95 | 3.62 | 662 | 388813 | 17 | 480 | 5 | 0 |
| sky_off | 20.15 | 0.06 | -2.04 | 91 | 23.94 | 3.64 | 666 | 387963 | 17 | 479 | 1 | 0 |
| blended_off | 22.08 | 0.02 | -0.11 | 100 | 25.86 | 3.60 | 658 | 387850 | 15 | 469 | 9 | 0 |
| discard_off | 15.68 | 0.02 | -6.51 | 71 | 19.05 | 3.20 | 476 | 325923 | 13 | 458 | 191 | 0 |
| tex_tiny | 21.38 | 0.01 | -0.81 | 96 | 25.08 | 3.53 | 667 | 389307 | 18 | 5 | 0 | 0 |
| tex_lod_bias | 21.85 | 0.01 | -0.34 | 98 | 25.65 | 3.63 | 667 | 389307 | 18 | 481 | 0 | 0 |
| depth_store | 22.42 | 0.03 | 0.23 | 101 | 26.22 | 3.62 | 667 | 389307 | 18 | 481 | 0 | 32640 |
| no_point_lights | 22.20 | 0.04 | 0.01 | 100 | 26.01 | 3.64 | 667 | 389307 | 18 | 481 | 0 | 0 |
| no_point_lights_unlit | 18.62 | 0.02 | -3.57 | 84 | 22.04 | 3.25 | 667 | 389307 | 18 | 85 | 0 | 0 |
| flat_no_blend | 13.48 | 0.01 | -8.71 | 61 | 16.66 | 3.01 | 658 | 387850 | 15 | 0 | 9 | 0 |
| pl_framewide | 22.25 | 0.02 | 0.06 | 100 | 26.06 | 3.63 | 667 | 389307 | 18 | 481 | 0 | 0 |
| terrain_rowmajor | 22.80 | 0.09 | 0.61 | 103 | 26.59 | 3.64 | 667 | 389307 | 18 | 481 | 0 | 0 |
| mesh_lod_off | 23.10 | 0.04 | 0.91 | 104 | 26.50 | 3.24 | 667 | 429959 | 18 | 481 | 0 | 0 |
| baseline_end | 22.24 | 0.04 | 0.05 | 100 | 25.96 | 3.57 | 667 | 389307 | 18 | 481 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (5%)
- fragment shading (baseline - flat_frag): 8.52 ms (38%); vertex + raster + HSR floor 13.67 ms
- pixel-proportional work from the 1/4-area viewport: 5.48 ms (25%), rest 16.71 ms
- vertex-bound floor (flat_half_res - clear_only): 12.48 ms
- terrain: +5.37 ms (+24%) [terrain_off]
- full-detail statics: +7.30 ms (+33%) [statics_off]
- actors: +0.53 ms (+2%) [actors_off]
- object LOD: +2.62 ms (+12%) [lod_off]
- tree LOD cards: +0.72 ms (+3%) [treelod_off]
- grass: +0.02 ms (+0%) [grass_off]
- water: +0.02 ms (+0%) [water_off]
- sky + clouds: +2.04 ms (+9%) [sky_off]
- blended (effects): +0.11 ms (+0%) [blended_off]
- all alpha-tested draws: +6.51 ms (+29%) [discard_off]
- discard instruction (vs opaque): +5.09 ms (+23%) [no_discard]
- lighting/fog/grade in lit fragment programs: +3.62 ms (+16%) [unlit_frag]
- normal mapping: +0.71 ms (+3%) [no_normalmap]
- specular: +0.04 ms (+0%) [no_specular]
- terrain layers 2-5: +1.54 ms (+7%) [terrain_1layer]
- texture fetch bandwidth: +0.81 ms (+4%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.34 ms (+2%) [tex_lod_bias]
- point lights (T-P3): -0.01 ms (-0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +3.57 ms (+16%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +8.71 ms (+39%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.06 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.61 ms saved (+3%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +0.91 ms saved (+4%) [mesh_lod_off]
- run-1 timing method vs clean: 29.63 vs 22.19 ms (+7.44 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.05 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## meadow_grass

Pose [14336, -22528, -3280] yaw 0.0 pitch -8.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 76493/81920 KB, main 23413/32768 KB; textures 545 (no mips 0, in main 42), meshes in main 33.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 21.74 | 0.01 | 0.00 | 100 | 27.27 | 5.36 | 1060 | 314923 | 22 | 410 | 0 | 0 |
| baseline_run1 | 27.83 | 0.00 | 6.09 | 128 | 33.40 | 5.40 | 1060 | 314923 | 22 | 410 | 0 | 0 |
| clear_only | 1.05 | 0.00 | -20.70 | 5 | 4.11 | 2.91 | 0 | 0 | 2 | 0 | 1060 | 0 |
| flat_frag | 12.74 | 0.01 | -9.00 | 59 | 17.65 | 4.76 | 1060 | 314923 | 20 | 0 | 0 | 0 |
| half_res_viewport | 15.99 | 0.02 | -5.76 | 74 | 21.71 | 5.55 | 1060 | 314923 | 22 | 410 | 0 | 0 |
| flat_half_res | 11.85 | 0.00 | -9.90 | 54 | 16.77 | 4.77 | 1060 | 314923 | 20 | 0 | 0 | 0 |
| no_discard | 16.26 | 0.01 | -5.49 | 75 | 21.91 | 5.49 | 1060 | 314923 | 22 | 410 | 0 | 0 |
| unlit_frag | 17.25 | 0.07 | -4.49 | 79 | 22.59 | 5.16 | 1060 | 314923 | 22 | 143 | 0 | 0 |
| no_normalmap | 20.12 | 0.06 | -1.63 | 93 | 25.62 | 5.32 | 1060 | 314923 | 20 | 349 | 0 | 0 |
| no_specular | 21.22 | 0.02 | -0.52 | 98 | 26.84 | 5.47 | 1060 | 314923 | 21 | 410 | 0 | 0 |
| terrain_1layer | 19.56 | 0.10 | -2.19 | 90 | 25.11 | 5.36 | 1060 | 314923 | 22 | 213 | 0 | 0 |
| terrain_off | 18.87 | 0.01 | -2.87 | 87 | 24.14 | 5.07 | 939 | 252971 | 21 | 198 | 121 | 0 |
| statics_off | 13.86 | 0.01 | -7.88 | 64 | 17.72 | 3.71 | 212 | 188842 | 18 | 266 | 848 | 0 |
| occlusion_off | 21.76 | 0.00 | 0.01 | 100 | 27.28 | 5.37 | 1060 | 314923 | 22 | 410 | 0 | 0 |
| actors_off | 21.08 | 0.02 | -0.66 | 97 | 26.67 | 5.42 | 1035 | 295590 | 18 | 388 | 25 | 0 |
| lod_off | 19.29 | 0.04 | -2.45 | 89 | 24.91 | 5.48 | 1044 | 222155 | 21 | 392 | 16 | 0 |
| treelod_off | 21.22 | 0.08 | -0.52 | 98 | 26.86 | 5.48 | 1035 | 311205 | 21 | 409 | 25 | 0 |
| grass_off | 20.30 | 0.09 | -1.45 | 93 | 25.93 | 5.50 | 1048 | 306537 | 21 | 407 | 12 | 0 |
| water_off | 21.76 | 0.10 | 0.01 | 100 | 27.48 | 5.52 | 1053 | 314299 | 19 | 409 | 7 | 0 |
| sky_off | 20.41 | 0.02 | -1.34 | 94 | 26.09 | 5.52 | 1059 | 313579 | 21 | 408 | 1 | 0 |
| blended_off | 21.69 | 0.01 | -0.06 | 100 | 27.31 | 5.48 | 1048 | 312945 | 17 | 393 | 12 | 0 |
| discard_off | 14.90 | 0.02 | -6.84 | 69 | 19.87 | 4.80 | 736 | 254525 | 17 | 364 | 324 | 0 |
| tex_tiny | 20.58 | 0.04 | -1.16 | 95 | 26.22 | 5.50 | 1060 | 314923 | 22 | 5 | 0 | 0 |
| tex_lod_bias | 21.18 | 0.00 | -0.57 | 97 | 26.86 | 5.54 | 1060 | 314923 | 22 | 410 | 0 | 0 |
| depth_store | 22.01 | 0.02 | 0.26 | 101 | 27.82 | 5.62 | 1060 | 314923 | 22 | 410 | 0 | 32640 |
| no_point_lights | 21.79 | 0.05 | 0.05 | 100 | 27.59 | 5.62 | 1060 | 314923 | 22 | 410 | 0 | 0 |
| no_point_lights_unlit | 17.25 | 0.05 | -4.50 | 79 | 22.59 | 5.20 | 1060 | 314923 | 22 | 143 | 0 | 0 |
| flat_no_blend | 12.69 | 0.01 | -9.06 | 58 | 17.73 | 4.85 | 1048 | 312945 | 17 | 0 | 12 | 0 |
| pl_framewide | 21.80 | 0.02 | 0.05 | 100 | 27.51 | 5.54 | 1060 | 314923 | 22 | 410 | 0 | 0 |
| terrain_rowmajor | 22.21 | 0.11 | 0.46 | 102 | 27.92 | 5.55 | 1060 | 314923 | 22 | 410 | 0 | 0 |
| mesh_lod_off | 24.20 | 0.06 | 2.46 | 111 | 28.82 | 4.48 | 1064 | 426209 | 22 | 411 | 0 | 0 |
| baseline_end | 21.83 | 0.10 | 0.08 | 100 | 27.35 | 5.36 | 1060 | 314923 | 22 | 410 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (5%)
- fragment shading (baseline - flat_frag): 9.00 ms (41%); vertex + raster + HSR floor 12.74 ms
- pixel-proportional work from the 1/4-area viewport: 7.67 ms (35%), rest 14.07 ms
- vertex-bound floor (flat_half_res - clear_only): 10.80 ms
- terrain: +2.87 ms (+13%) [terrain_off]
- full-detail statics: +7.88 ms (+36%) [statics_off]
- actors: +0.66 ms (+3%) [actors_off]
- object LOD: +2.45 ms (+11%) [lod_off]
- tree LOD cards: +0.52 ms (+2%) [treelod_off]
- grass: +1.45 ms (+7%) [grass_off]
- water: -0.01 ms (-0%) [water_off]
- sky + clouds: +1.34 ms (+6%) [sky_off]
- blended (effects): +0.06 ms (+0%) [blended_off]
- all alpha-tested draws: +6.84 ms (+31%) [discard_off]
- discard instruction (vs opaque): +5.49 ms (+25%) [no_discard]
- lighting/fog/grade in lit fragment programs: +4.49 ms (+21%) [unlit_frag]
- normal mapping: +1.63 ms (+7%) [no_normalmap]
- specular: +0.52 ms (+2%) [no_specular]
- terrain layers 2-5: +2.19 ms (+10%) [terrain_1layer]
- texture fetch bandwidth: +1.16 ms (+5%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.57 ms (+3%) [tex_lod_bias]
- point lights (T-P3): -0.05 ms (-0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +4.50 ms (+21%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +9.06 ms (+42%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.05 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.46 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +2.46 ms saved (+11%) [mesh_lod_off]
- run-1 timing method vs clean: 27.83 vs 21.74 ms (+6.09 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.08 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_overlook

Pose [17500, -53500, 4600] yaw 30.0 pitch -15.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 78133/81920 KB, main 24221/32768 KB; textures 581 (no mips 0, in main 42), meshes in main 34.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 25.36 | 0.02 | 0.00 | 100 | 31.56 | 6.03 | 1201 | 443229 | 22 | 374 | 0 | 0 |
| baseline_run1 | 27.13 | 0.00 | 1.77 | 107 | 33.36 | 6.06 | 1201 | 443229 | 22 | 374 | 0 | 0 |
| clear_only | 1.05 | 0.00 | -24.31 | 4 | 4.57 | 3.36 | 0 | 0 | 2 | 0 | 1201 | 0 |
| flat_frag | 16.66 | 0.03 | -8.71 | 66 | 22.21 | 5.41 | 1201 | 443229 | 22 | 0 | 0 | 0 |
| half_res_viewport | 21.01 | 0.31 | -4.36 | 83 | 27.38 | 6.20 | 1201 | 443229 | 22 | 374 | 0 | 0 |
| flat_half_res | 16.10 | 0.00 | -9.26 | 63 | 21.68 | 5.42 | 1201 | 443229 | 22 | 0 | 0 | 0 |
| no_discard | 19.94 | 0.01 | -5.43 | 79 | 26.16 | 6.08 | 1201 | 443229 | 22 | 374 | 0 | 0 |
| unlit_frag | 20.37 | 0.02 | -4.99 | 80 | 26.38 | 5.83 | 1201 | 443229 | 22 | 128 | 0 | 0 |
| no_normalmap | 23.25 | 0.01 | -2.11 | 92 | 29.45 | 6.05 | 1201 | 443229 | 20 | 327 | 0 | 0 |
| no_specular | 24.72 | 0.06 | -0.64 | 97 | 31.04 | 6.15 | 1201 | 443229 | 21 | 374 | 0 | 0 |
| terrain_1layer | 23.01 | 0.02 | -2.35 | 91 | 29.25 | 6.07 | 1201 | 443229 | 22 | 187 | 0 | 0 |
| terrain_off | 22.48 | 0.05 | -2.89 | 89 | 28.39 | 5.79 | 1074 | 378205 | 21 | 169 | 127 | 0 |
| statics_off | 14.38 | 0.01 | -10.98 | 57 | 18.76 | 4.23 | 264 | 244075 | 18 | 261 | 937 | 0 |
| occlusion_off | 25.37 | 0.01 | 0.00 | 100 | 31.53 | 6.02 | 1201 | 443229 | 22 | 374 | 0 | 0 |
| actors_off | 24.86 | 0.03 | -0.50 | 98 | 31.20 | 6.17 | 1178 | 428126 | 18 | 353 | 23 | 0 |
| lod_off | 21.49 | 0.06 | -3.87 | 85 | 27.83 | 6.17 | 1176 | 288433 | 21 | 350 | 25 | 0 |
| treelod_off | 23.90 | 0.03 | -1.46 | 94 | 30.13 | 6.08 | 1134 | 438147 | 21 | 373 | 67 | 0 |
| grass_off | 25.37 | 0.02 | 0.01 | 100 | 31.71 | 6.18 | 1199 | 443175 | 21 | 372 | 2 | 0 |
| water_off | 25.18 | 0.01 | -0.19 | 99 | 31.51 | 6.17 | 1188 | 442135 | 19 | 373 | 13 | 0 |
| sky_off | 24.63 | 0.00 | -0.74 | 97 | 30.97 | 6.19 | 1200 | 441885 | 21 | 372 | 1 | 0 |
| blended_off | 25.14 | 0.03 | -0.22 | 99 | 31.46 | 6.15 | 1189 | 440549 | 18 | 360 | 12 | 0 |
| discard_off | 17.50 | 0.02 | -7.87 | 69 | 22.83 | 5.19 | 729 | 352217 | 16 | 332 | 472 | 0 |
| tex_tiny | 24.12 | 0.02 | -1.25 | 95 | 30.44 | 6.16 | 1201 | 443229 | 22 | 5 | 0 | 0 |
| tex_lod_bias | 24.39 | 0.02 | -0.98 | 96 | 30.75 | 6.20 | 1201 | 443229 | 22 | 374 | 0 | 0 |
| depth_store | 25.60 | 0.00 | 0.23 | 101 | 31.95 | 6.20 | 1201 | 443229 | 22 | 374 | 0 | 32640 |
| no_point_lights | 25.36 | 0.02 | 0.00 | 100 | 31.73 | 6.21 | 1201 | 443229 | 22 | 374 | 0 | 0 |
| no_point_lights_unlit | 20.38 | 0.00 | -4.99 | 80 | 26.36 | 5.81 | 1201 | 443229 | 22 | 128 | 0 | 0 |
| flat_no_blend | 16.48 | 0.03 | -8.89 | 65 | 22.01 | 5.38 | 1189 | 440549 | 18 | 0 | 12 | 0 |
| pl_framewide | 25.39 | 0.02 | 0.02 | 100 | 31.75 | 6.21 | 1201 | 443229 | 22 | 374 | 0 | 0 |
| terrain_rowmajor | 25.81 | 0.01 | 0.45 | 102 | 32.18 | 6.20 | 1201 | 443229 | 22 | 374 | 0 | 0 |
| mesh_lod_off | 28.32 | 0.05 | 2.95 | 112 | 33.34 | 4.85 | 1203 | 571216 | 22 | 374 | 0 | 0 |
| baseline_end | 25.40 | 0.00 | 0.04 | 100 | 31.55 | 6.02 | 1201 | 443229 | 22 | 374 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (4%)
- fragment shading (baseline - flat_frag): 8.71 ms (34%); vertex + raster + HSR floor 16.66 ms
- pixel-proportional work from the 1/4-area viewport: 5.81 ms (23%), rest 19.55 ms
- vertex-bound floor (flat_half_res - clear_only): 15.05 ms
- terrain: +2.89 ms (+11%) [terrain_off]
- full-detail statics: +10.98 ms (+43%) [statics_off]
- actors: +0.50 ms (+2%) [actors_off]
- object LOD: +3.87 ms (+15%) [lod_off]
- tree LOD cards: +1.46 ms (+6%) [treelod_off]
- grass: -0.01 ms (-0%) [grass_off]
- water: +0.19 ms (+1%) [water_off]
- sky + clouds: +0.74 ms (+3%) [sky_off]
- blended (effects): +0.22 ms (+1%) [blended_off]
- all alpha-tested draws: +7.87 ms (+31%) [discard_off]
- discard instruction (vs opaque): +5.43 ms (+21%) [no_discard]
- lighting/fog/grade in lit fragment programs: +4.99 ms (+20%) [unlit_frag]
- normal mapping: +2.11 ms (+8%) [no_normalmap]
- specular: +0.64 ms (+3%) [no_specular]
- terrain layers 2-5: +2.35 ms (+9%) [terrain_1layer]
- texture fetch bandwidth: +1.25 ms (+5%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.98 ms (+4%) [tex_lod_bias]
- point lights (T-P3): -0.00 ms (-0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +4.99 ms (+20%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +8.89 ms (+35%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.02 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.45 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +2.95 ms saved (+12%) [mesh_lod_off]
- run-1 timing method vs clean: 27.13 vs 25.36 ms (+1.77 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.04 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_inn

Pose [-285, -168, 118] yaw -60.0 pitch -5.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 76013/81920 KB, main 23333/32768 KB; textures 646 (no mips 0, in main 47), meshes in main 27.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 16.82 | 0.05 | 0.00 | 100 | 19.61 | 2.63 | 438 | 110654 | 26 | 215 | 0 | 0 |
| baseline_run1 | 30.59 | 0.07 | 13.77 | 182 | 33.36 | 2.62 | 438 | 110654 | 26 | 215 | 0 | 0 |
| clear_only | 1.06 | 0.01 | -15.77 | 6 | 2.66 | 1.46 | 0 | 0 | 2 | 0 | 438 | 0 |
| flat_frag | 7.50 | 0.01 | -9.32 | 45 | 10.03 | 2.39 | 438 | 110654 | 26 | 0 | 0 | 0 |
| half_res_viewport | 11.39 | 0.09 | -5.44 | 68 | 14.26 | 2.71 | 438 | 110654 | 26 | 215 | 0 | 0 |
| flat_half_res | 7.00 | 0.00 | -9.83 | 42 | 9.55 | 2.39 | 438 | 110654 | 26 | 0 | 0 | 0 |
| no_discard | 12.99 | 0.02 | -3.83 | 77 | 15.83 | 2.69 | 438 | 110654 | 26 | 215 | 0 | 0 |
| unlit_frag | 8.83 | 0.01 | -8.00 | 52 | 11.54 | 2.57 | 438 | 110654 | 26 | 125 | 0 | 0 |
| no_normalmap | 9.27 | 0.01 | -7.56 | 55 | 11.98 | 2.56 | 438 | 110654 | 25 | 125 | 0 | 0 |
| no_specular | 16.66 | 0.03 | -0.16 | 99 | 19.46 | 2.67 | 438 | 110654 | 25 | 215 | 0 | 0 |
| terrain_1layer | 16.81 | 0.01 | -0.02 | 100 | 19.65 | 2.69 | 438 | 110654 | 26 | 215 | 0 | 0 |
| terrain_off | 16.79 | 0.01 | -0.03 | 100 | 19.63 | 2.69 | 438 | 110654 | 26 | 215 | 0 | 0 |
| statics_off | 6.76 | 0.01 | -10.06 | 40 | 8.70 | 1.78 | 77 | 34344 | 18 | 59 | 361 | 0 |
| occlusion_off | 16.83 | 0.05 | 0.01 | 100 | 19.61 | 2.64 | 438 | 110654 | 26 | 215 | 0 | 0 |
| actors_off | 15.47 | 0.03 | -1.35 | 92 | 18.06 | 2.45 | 378 | 77542 | 20 | 170 | 60 | 0 |
| lod_off | 16.82 | 0.00 | -0.00 | 100 | 19.68 | 2.71 | 438 | 110654 | 26 | 215 | 0 | 0 |
| treelod_off | 16.83 | 0.03 | 0.01 | 100 | 19.70 | 2.73 | 438 | 110654 | 26 | 215 | 0 | 0 |
| grass_off | 16.81 | 0.01 | -0.01 | 100 | 19.67 | 2.71 | 438 | 110654 | 26 | 215 | 0 | 0 |
| water_off | 16.81 | 0.01 | -0.01 | 100 | 19.64 | 2.68 | 438 | 110654 | 26 | 215 | 0 | 0 |
| sky_off | 16.82 | 0.02 | 0.00 | 100 | 19.67 | 2.69 | 438 | 110654 | 26 | 215 | 0 | 0 |
| blended_off | 15.77 | 0.01 | -1.05 | 94 | 18.48 | 2.54 | 401 | 105558 | 12 | 177 | 37 | 0 |
| discard_off | 14.98 | 0.03 | -1.85 | 89 | 17.69 | 2.56 | 393 | 96815 | 21 | 198 | 45 | 0 |
| tex_tiny | 16.44 | 0.02 | -0.39 | 98 | 19.24 | 2.65 | 438 | 110654 | 26 | 2 | 0 | 0 |
| tex_lod_bias | 16.80 | 0.00 | -0.02 | 100 | 19.66 | 2.70 | 438 | 110654 | 26 | 215 | 0 | 0 |
| depth_store | 17.00 | 0.03 | 0.18 | 101 | 19.85 | 2.70 | 438 | 110654 | 26 | 215 | 0 | 32640 |
| no_point_lights | 11.92 | 0.02 | -4.90 | 71 | 14.49 | 2.41 | 438 | 110654 | 24 | 185 | 0 | 0 |
| no_point_lights_unlit | 7.24 | 0.00 | -9.59 | 43 | 9.64 | 2.26 | 438 | 110654 | 24 | 109 | 0 | 0 |
| flat_no_blend | 6.98 | 0.02 | -9.84 | 41 | 9.40 | 2.28 | 401 | 105558 | 12 | 0 | 37 | 0 |
| pl_framewide | 17.23 | 0.02 | 0.41 | 102 | 19.77 | 2.39 | 438 | 110654 | 23 | 183 | 0 | 0 |
| terrain_rowmajor | 16.81 | 0.02 | -0.01 | 100 | 19.64 | 2.68 | 438 | 110654 | 26 | 215 | 0 | 0 |
| mesh_lod_off | 17.72 | 0.01 | 0.90 | 105 | 20.07 | 2.19 | 438 | 152840 | 26 | 215 | 0 | 0 |
| baseline_end | 16.81 | 0.01 | -0.02 | 100 | 19.60 | 2.63 | 438 | 110654 | 26 | 215 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.06 ms (6%)
- fragment shading (baseline - flat_frag): 9.32 ms (55%); vertex + raster + HSR floor 7.50 ms
- pixel-proportional work from the 1/4-area viewport: 7.25 ms (43%), rest 9.57 ms
- vertex-bound floor (flat_half_res - clear_only): 5.94 ms
- terrain: +0.03 ms (+0%) [terrain_off]
- full-detail statics: +10.06 ms (+60%) [statics_off]
- actors: +1.35 ms (+8%) [actors_off]
- object LOD: +0.00 ms (+0%) [lod_off]
- tree LOD cards: -0.01 ms (-0%) [treelod_off]
- grass: +0.01 ms (+0%) [grass_off]
- water: +0.01 ms (+0%) [water_off]
- sky + clouds: -0.00 ms (-0%) [sky_off]
- blended (effects): +1.05 ms (+6%) [blended_off]
- all alpha-tested draws: +1.85 ms (+11%) [discard_off]
- discard instruction (vs opaque): +3.83 ms (+23%) [no_discard]
- lighting/fog/grade in lit fragment programs: +8.00 ms (+48%) [unlit_frag]
- normal mapping: +7.56 ms (+45%) [no_normalmap]
- specular: +0.16 ms (+1%) [no_specular]
- terrain layers 2-5: +0.02 ms (+0%) [terrain_1layer]
- texture fetch bandwidth: +0.39 ms (+2%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.02 ms (+0%) [tex_lod_bias]
- point lights (T-P3): +4.90 ms (+29%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +9.59 ms (+57%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +9.84 ms (+59%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.41 ms saved (+2%) [pl_framewide]
- E6 terrain band index order (row-major minus band): -0.01 ms saved (-0%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +0.90 ms saved (+5%) [mesh_lod_off]
- run-1 timing method vs clean: 30.59 vs 16.82 ms (+13.77 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.02 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## Summary

| pose | baseline ms | floor ms | fragment ms | pixel-proportional ms |
|---|---:|---:|---:|---:|
| riverwood_bridge | 28.61 | 1.05 | 9.23 | 8.15 |
| whiterun_vista | 22.19 | 1.05 | 8.52 | 5.48 |
| meadow_grass | 21.74 | 1.05 | 9.00 | 7.67 |
| riverwood_overlook | 25.36 | 1.05 | 8.71 | 5.81 |
| riverwood_inn | 16.82 | 1.06 | 9.32 | 7.25 |
