# GPU attribution matrix

Label: **HARDWARE**; build 7c9bef2; 310 rows.

Samples per row 16, warm-up 6 frames, passes 2, run time 275.5 s.

GPU time = sampled frame, sceGxmEndScene -> fragment done, median per row, then median over passes (`clean` timing: vblank 0, display queue drained, GPU idle at scene start). Scene = sceGxmBeginScene -> done (includes vertex work overlapped with CPU submission). Spread = max - min over passes.


## riverwood_bridge

Pose [21600, -45600, -3] yaw 20.0 pitch 0.0 hour 12.0, settled at frame 164. GPU memory: CDRAM 74343/81920 KB, main 24422/32768 KB; textures 513 (no mips 0, in main 49), meshes in main 38.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 41.15 | 0.18 | 0.00 | 100 | 51.69 | 10.36 | 1859 | 683033 | 47 | 719 | 0 | 32640 |
| baseline_run1 | 41.06 | 0.04 | -0.09 | 100 | 51.68 | 10.40 | 1859 | 683033 | 47 | 719 | 0 | 32640 |
| clear_only | 1.06 | 0.02 | -40.09 | 3 | 7.23 | 6.00 | 0 | 0 | 2 | 0 | 1859 | 0 |
| flat_frag | 31.39 | 0.11 | -9.76 | 76 | 40.82 | 9.23 | 1859 | 683033 | 39 | 0 | 0 | 32640 |
| half_res_viewport | 28.10 | 0.03 | -13.05 | 68 | 38.76 | 10.50 | 1859 | 683033 | 47 | 719 | 0 | 0 |
| flat_half_res | 23.10 | 0.02 | -18.05 | 56 | 32.50 | 9.23 | 1859 | 683033 | 39 | 0 | 0 | 0 |
| no_discard | 34.72 | 0.03 | -6.43 | 84 | 45.37 | 10.49 | 1859 | 683033 | 47 | 719 | 0 | 32640 |
| unlit_frag | 35.54 | 0.06 | -5.62 | 86 | 45.73 | 9.98 | 1859 | 683033 | 47 | 260 | 0 | 32640 |
| no_normalmap | 34.01 | 0.04 | -7.14 | 83 | 44.51 | 10.29 | 1859 | 683033 | 46 | 641 | 0 | 32640 |
| no_specular | 41.24 | 0.09 | 0.09 | 100 | 51.87 | 10.46 | 1859 | 683033 | 46 | 719 | 0 | 32640 |
| terrain_1layer | 40.70 | 0.04 | -0.46 | 99 | 51.14 | 10.28 | 1859 | 683033 | 47 | 350 | 0 | 32640 |
| terrain_off | 37.98 | 0.00 | -3.17 | 92 | 47.93 | 9.77 | 1661 | 581657 | 46 | 332 | 198 | 32640 |
| statics_off | 16.71 | 0.01 | -24.44 | 41 | 24.30 | 7.40 | 402 | 306453 | 30 | 546 | 1457 | 0 |
| actors_off | 39.67 | 0.08 | -1.49 | 96 | 50.21 | 10.31 | 1814 | 654202 | 42 | 682 | 45 | 32640 |
| lod_off | 31.74 | 0.00 | -9.41 | 77 | 42.31 | 10.39 | 1828 | 532084 | 46 | 695 | 31 | 0 |
| treelod_off | 40.55 | 0.05 | -0.60 | 99 | 51.12 | 10.41 | 1830 | 678875 | 46 | 718 | 29 | 32640 |
| grass_off | 40.97 | 0.10 | -0.18 | 100 | 51.77 | 10.50 | 1859 | 683033 | 47 | 719 | 0 | 32640 |
| water_off | 41.23 | 0.89 | 0.07 | 100 | 51.89 | 10.46 | 1842 | 681195 | 46 | 716 | 17 | 32640 |
| sky_off | 40.51 | 0.02 | -0.65 | 98 | 51.20 | 10.50 | 1858 | 681689 | 46 | 717 | 1 | 32640 |
| blended_off | 38.93 | 0.01 | -2.22 | 95 | 49.25 | 10.12 | 1760 | 660969 | 19 | 590 | 99 | 32640 |
| discard_off | 22.25 | 0.01 | -18.90 | 54 | 31.52 | 9.08 | 1175 | 521250 | 41 | 669 | 684 | 0 |
| tex_tiny | 39.98 | 0.05 | -1.18 | 97 | 50.63 | 10.46 | 1859 | 683033 | 47 | 5 | 0 | 32640 |
| tex_lod_bias | 40.73 | 0.08 | -0.42 | 99 | 51.40 | 10.49 | 1859 | 683033 | 47 | 719 | 0 | 32640 |
| depth_store | 41.78 | 0.03 | 0.62 | 102 | 52.53 | 10.52 | 1859 | 683033 | 47 | 719 | 0 | 32640 |
| no_point_lights | 40.18 | 0.01 | -0.97 | 98 | 50.05 | 9.64 | 1859 | 683033 | 44 | 708 | 0 | 32640 |
| no_point_lights_unlit | 35.77 | 0.10 | -5.38 | 87 | 45.04 | 9.10 | 1859 | 683033 | 44 | 253 | 0 | 32640 |
| flat_no_blend | 29.65 | 0.01 | -11.50 | 72 | 38.85 | 9.03 | 1760 | 660969 | 19 | 0 | 99 | 32640 |
| pl_framewide | 55.37 | 0.02 | 14.22 | 135 | 65.35 | 9.78 | 1859 | 683033 | 43 | 704 | 0 | 32640 |
| terrain_rowmajor | 41.72 | 0.06 | 0.57 | 101 | 52.40 | 10.49 | 1859 | 683033 | 47 | 719 | 0 | 32640 |
| mesh_lod_off | 47.84 | 0.03 | 6.69 | 116 | 56.66 | 8.65 | 1860 | 886118 | 47 | 719 | 0 | 32640 |
| baseline_end | 41.04 | 0.02 | -0.12 | 100 | 51.62 | 10.37 | 1859 | 683033 | 47 | 719 | 0 | 32640 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.06 ms (3%)
- fragment shading (baseline - flat_frag): 9.76 ms (24%); vertex + raster + HSR floor 31.39 ms
- pixel-proportional work from the 1/4-area viewport: 17.41 ms (42%), rest 23.75 ms
- vertex-bound floor (flat_half_res - clear_only): 22.04 ms
- terrain: +3.17 ms (+8%) [terrain_off]
- full-detail statics: +24.44 ms (+59%) [statics_off]
- actors: +1.49 ms (+4%) [actors_off]
- object LOD: +9.41 ms (+23%) [lod_off]
- tree LOD cards: +0.60 ms (+1%) [treelod_off]
- grass: +0.18 ms (+0%) [grass_off]
- water: -0.07 ms (-0%) [water_off]
- sky + clouds: +0.65 ms (+2%) [sky_off]
- blended (effects): +2.22 ms (+5%) [blended_off]
- all alpha-tested draws: +18.90 ms (+46%) [discard_off]
- discard instruction (vs opaque): +6.43 ms (+16%) [no_discard]
- lighting/fog/grade in lit fragment programs: +5.62 ms (+14%) [unlit_frag]
- normal mapping: +7.14 ms (+17%) [no_normalmap]
- specular: -0.09 ms (-0%) [no_specular]
- terrain layers 2-5: +0.46 ms (+1%) [terrain_1layer]
- texture fetch bandwidth: +1.18 ms (+3%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.42 ms (+1%) [tex_lod_bias]
- point lights (T-P3): +0.97 ms (+2%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +5.38 ms (+13%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +11.50 ms (+28%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +14.22 ms saved (+35%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.57 ms saved (+1%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +6.69 ms saved (+16%) [mesh_lod_off]
- run-1 timing method vs clean: 41.06 vs 41.15 ms (-0.09 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.12 ms
- partial-render probe: baseline 32640 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## whiterun_vista

Pose [24500, -30500, 1600] yaw -15.0 pitch -6.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 74516/81920 KB, main 24422/32768 KB; textures 513 (no mips 0, in main 49), meshes in main 38.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 22.24 | 0.11 | 0.00 | 100 | 25.94 | 3.54 | 669 | 390429 | 18 | 471 | 0 | 0 |
| baseline_run1 | 29.65 | 0.04 | 7.41 | 133 | 33.36 | 3.52 | 669 | 390429 | 18 | 471 | 0 | 0 |
| clear_only | 1.05 | 0.00 | -21.19 | 5 | 2.96 | 1.75 | 0 | 0 | 2 | 0 | 669 | 0 |
| flat_frag | 13.69 | 0.01 | -8.55 | 62 | 16.87 | 3.01 | 669 | 390429 | 18 | 0 | 0 | 0 |
| half_res_viewport | 18.35 | 0.04 | -3.90 | 82 | 22.13 | 3.60 | 669 | 390429 | 18 | 471 | 0 | 0 |
| flat_half_res | 13.55 | 0.01 | -8.69 | 61 | 16.72 | 3.02 | 669 | 390429 | 18 | 0 | 0 | 0 |
| no_discard | 17.20 | 0.01 | -5.04 | 77 | 20.92 | 3.54 | 669 | 390429 | 18 | 471 | 0 | 0 |
| unlit_frag | 18.62 | 0.06 | -3.62 | 84 | 22.05 | 3.27 | 669 | 390429 | 18 | 83 | 0 | 0 |
| no_normalmap | 21.49 | 0.00 | -0.75 | 97 | 25.19 | 3.54 | 669 | 390429 | 16 | 445 | 0 | 0 |
| no_specular | 22.20 | 0.03 | -0.04 | 100 | 25.96 | 3.58 | 669 | 390429 | 17 | 471 | 0 | 0 |
| terrain_1layer | 20.65 | 0.03 | -1.59 | 93 | 24.09 | 3.29 | 669 | 390429 | 18 | 118 | 0 | 0 |
| terrain_off | 16.91 | 0.07 | -5.34 | 76 | 19.91 | 2.85 | 459 | 282909 | 17 | 100 | 210 | 0 |
| statics_off | 14.97 | 0.00 | -7.27 | 67 | 17.98 | 2.84 | 301 | 248126 | 14 | 418 | 368 | 0 |
| actors_off | 21.60 | 0.02 | -0.64 | 97 | 25.27 | 3.50 | 646 | 375326 | 14 | 450 | 23 | 0 |
| lod_off | 19.54 | 0.05 | -2.70 | 88 | 23.23 | 3.52 | 649 | 271676 | 17 | 453 | 20 | 0 |
| treelod_off | 21.46 | 0.02 | -0.78 | 96 | 25.12 | 3.51 | 636 | 387225 | 17 | 470 | 33 | 0 |
| grass_off | 22.22 | 0.06 | -0.02 | 100 | 25.97 | 3.58 | 664 | 390039 | 17 | 469 | 5 | 0 |
| water_off | 22.21 | 0.07 | -0.03 | 100 | 25.98 | 3.57 | 664 | 389935 | 17 | 470 | 5 | 0 |
| sky_off | 20.16 | 0.00 | -2.08 | 91 | 23.93 | 3.59 | 668 | 389085 | 17 | 469 | 1 | 0 |
| blended_off | 22.15 | 0.01 | -0.10 | 100 | 25.89 | 3.59 | 658 | 387850 | 15 | 459 | 11 | 0 |
| discard_off | 15.74 | 0.04 | -6.51 | 71 | 19.05 | 3.16 | 478 | 327045 | 13 | 448 | 191 | 0 |
| tex_tiny | 21.43 | 0.01 | -0.82 | 96 | 25.12 | 3.52 | 669 | 390429 | 18 | 5 | 0 | 0 |
| tex_lod_bias | 21.98 | 0.05 | -0.26 | 99 | 25.77 | 3.63 | 669 | 390429 | 18 | 471 | 0 | 0 |
| depth_store | 22.46 | 0.03 | 0.21 | 101 | 26.22 | 3.59 | 669 | 390429 | 18 | 471 | 0 | 32640 |
| no_point_lights | 22.26 | 0.06 | 0.02 | 100 | 26.00 | 3.59 | 669 | 390429 | 18 | 471 | 0 | 0 |
| no_point_lights_unlit | 18.63 | 0.03 | -3.61 | 84 | 22.07 | 3.26 | 669 | 390429 | 18 | 83 | 0 | 0 |
| flat_no_blend | 13.56 | 0.02 | -8.68 | 61 | 16.69 | 3.00 | 658 | 387850 | 15 | 0 | 11 | 0 |
| pl_framewide | 22.27 | 0.12 | 0.03 | 100 | 26.03 | 3.60 | 669 | 390429 | 18 | 471 | 0 | 0 |
| terrain_rowmajor | 22.88 | 0.02 | 0.63 | 103 | 26.62 | 3.59 | 669 | 390429 | 18 | 471 | 0 | 0 |
| mesh_lod_off | 23.14 | 0.00 | 0.90 | 104 | 26.46 | 3.16 | 669 | 431081 | 18 | 471 | 0 | 0 |
| baseline_end | 22.24 | 0.04 | -0.01 | 100 | 25.96 | 3.54 | 669 | 390429 | 18 | 471 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (5%)
- fragment shading (baseline - flat_frag): 8.55 ms (38%); vertex + raster + HSR floor 13.69 ms
- pixel-proportional work from the 1/4-area viewport: 5.20 ms (23%), rest 17.05 ms
- vertex-bound floor (flat_half_res - clear_only): 12.50 ms
- terrain: +5.34 ms (+24%) [terrain_off]
- full-detail statics: +7.27 ms (+33%) [statics_off]
- actors: +0.64 ms (+3%) [actors_off]
- object LOD: +2.70 ms (+12%) [lod_off]
- tree LOD cards: +0.78 ms (+4%) [treelod_off]
- grass: +0.02 ms (+0%) [grass_off]
- water: +0.03 ms (+0%) [water_off]
- sky + clouds: +2.08 ms (+9%) [sky_off]
- blended (effects): +0.10 ms (+0%) [blended_off]
- all alpha-tested draws: +6.51 ms (+29%) [discard_off]
- discard instruction (vs opaque): +5.04 ms (+23%) [no_discard]
- lighting/fog/grade in lit fragment programs: +3.62 ms (+16%) [unlit_frag]
- normal mapping: +0.75 ms (+3%) [no_normalmap]
- specular: +0.04 ms (+0%) [no_specular]
- terrain layers 2-5: +1.59 ms (+7%) [terrain_1layer]
- texture fetch bandwidth: +0.82 ms (+4%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.26 ms (+1%) [tex_lod_bias]
- point lights (T-P3): -0.02 ms (-0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +3.61 ms (+16%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +8.68 ms (+39%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.03 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.63 ms saved (+3%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +0.90 ms saved (+4%) [mesh_lod_off]
- run-1 timing method vs clean: 29.65 vs 22.24 ms (+7.41 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.01 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## meadow_grass

Pose [14336, -22528, -3280] yaw 0.0 pitch -8.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 75886/81920 KB, main 23543/32768 KB; textures 545 (no mips 0, in main 44), meshes in main 36.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 21.70 | 0.00 | 0.00 | 100 | 27.34 | 5.45 | 1060 | 314923 | 22 | 416 | 0 | 0 |
| baseline_run1 | 27.79 | 0.04 | 6.09 | 128 | 33.42 | 5.45 | 1060 | 314923 | 22 | 416 | 0 | 0 |
| clear_only | 1.05 | 0.00 | -20.66 | 5 | 4.08 | 2.89 | 0 | 0 | 2 | 0 | 1060 | 0 |
| flat_frag | 12.68 | 0.05 | -9.02 | 58 | 17.64 | 4.78 | 1060 | 314923 | 20 | 0 | 0 | 0 |
| half_res_viewport | 16.35 | 0.03 | -5.35 | 75 | 22.01 | 5.52 | 1060 | 314923 | 22 | 416 | 0 | 0 |
| flat_half_res | 11.80 | 0.04 | -9.90 | 54 | 16.73 | 4.78 | 1060 | 314923 | 20 | 0 | 0 | 0 |
| no_discard | 16.18 | 0.01 | -5.52 | 75 | 21.79 | 5.45 | 1060 | 314923 | 22 | 416 | 0 | 0 |
| unlit_frag | 17.14 | 0.00 | -4.56 | 79 | 22.49 | 5.18 | 1060 | 314923 | 22 | 139 | 0 | 0 |
| no_normalmap | 20.07 | 0.04 | -1.64 | 92 | 25.55 | 5.33 | 1060 | 314923 | 20 | 355 | 0 | 0 |
| no_specular | 21.17 | 0.08 | -0.54 | 98 | 26.79 | 5.46 | 1060 | 314923 | 21 | 416 | 0 | 0 |
| terrain_1layer | 19.45 | 0.02 | -2.25 | 90 | 25.01 | 5.38 | 1060 | 314923 | 22 | 209 | 0 | 0 |
| terrain_off | 18.85 | 0.00 | -2.85 | 87 | 24.11 | 5.10 | 939 | 252971 | 21 | 198 | 121 | 0 |
| statics_off | 13.89 | 0.02 | -7.81 | 64 | 17.72 | 3.69 | 212 | 188842 | 18 | 272 | 848 | 0 |
| actors_off | 21.05 | 0.05 | -0.65 | 97 | 26.74 | 5.51 | 1035 | 295590 | 18 | 394 | 25 | 0 |
| lod_off | 19.19 | 0.04 | -2.52 | 88 | 24.91 | 5.54 | 1044 | 222155 | 21 | 398 | 16 | 0 |
| treelod_off | 21.17 | 0.01 | -0.53 | 98 | 26.84 | 5.50 | 1035 | 311205 | 21 | 415 | 25 | 0 |
| grass_off | 20.34 | 0.01 | -1.36 | 94 | 26.01 | 5.49 | 1048 | 306537 | 21 | 413 | 12 | 0 |
| water_off | 21.72 | 0.07 | 0.02 | 100 | 27.38 | 5.50 | 1053 | 314299 | 19 | 415 | 7 | 0 |
| sky_off | 20.37 | 0.03 | -1.33 | 94 | 26.08 | 5.53 | 1059 | 313579 | 21 | 414 | 1 | 0 |
| blended_off | 21.64 | 0.01 | -0.07 | 100 | 27.27 | 5.46 | 1048 | 312945 | 17 | 399 | 12 | 0 |
| discard_off | 14.86 | 0.01 | -6.84 | 68 | 19.80 | 4.79 | 736 | 254525 | 17 | 370 | 324 | 0 |
| tex_tiny | 20.56 | 0.02 | -1.14 | 95 | 26.21 | 5.50 | 1060 | 314923 | 22 | 5 | 0 | 0 |
| tex_lod_bias | 21.11 | 0.03 | -0.59 | 97 | 26.84 | 5.54 | 1060 | 314923 | 22 | 416 | 0 | 0 |
| depth_store | 21.96 | 0.03 | 0.26 | 101 | 27.65 | 5.54 | 1060 | 314923 | 22 | 416 | 0 | 32640 |
| no_point_lights | 21.71 | 0.03 | 0.01 | 100 | 27.40 | 5.51 | 1060 | 314923 | 22 | 416 | 0 | 0 |
| no_point_lights_unlit | 17.19 | 0.03 | -4.52 | 79 | 22.51 | 5.17 | 1060 | 314923 | 22 | 139 | 0 | 0 |
| flat_no_blend | 12.58 | 0.03 | -9.12 | 58 | 17.48 | 4.73 | 1048 | 312945 | 17 | 0 | 12 | 0 |
| pl_framewide | 21.72 | 0.03 | 0.02 | 100 | 27.42 | 5.52 | 1060 | 314923 | 22 | 416 | 0 | 0 |
| terrain_rowmajor | 22.16 | 0.03 | 0.46 | 102 | 27.83 | 5.52 | 1060 | 314923 | 22 | 416 | 0 | 0 |
| mesh_lod_off | 24.27 | 0.09 | 2.56 | 112 | 28.82 | 4.40 | 1064 | 426209 | 22 | 417 | 0 | 0 |
| baseline_end | 21.78 | 0.10 | 0.08 | 100 | 27.40 | 5.46 | 1060 | 314923 | 22 | 416 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (5%)
- fragment shading (baseline - flat_frag): 9.02 ms (42%); vertex + raster + HSR floor 12.68 ms
- pixel-proportional work from the 1/4-area viewport: 7.14 ms (33%), rest 14.56 ms
- vertex-bound floor (flat_half_res - clear_only): 10.76 ms
- terrain: +2.85 ms (+13%) [terrain_off]
- full-detail statics: +7.81 ms (+36%) [statics_off]
- actors: +0.65 ms (+3%) [actors_off]
- object LOD: +2.52 ms (+12%) [lod_off]
- tree LOD cards: +0.53 ms (+2%) [treelod_off]
- grass: +1.36 ms (+6%) [grass_off]
- water: -0.02 ms (-0%) [water_off]
- sky + clouds: +1.33 ms (+6%) [sky_off]
- blended (effects): +0.07 ms (+0%) [blended_off]
- all alpha-tested draws: +6.84 ms (+32%) [discard_off]
- discard instruction (vs opaque): +5.52 ms (+25%) [no_discard]
- lighting/fog/grade in lit fragment programs: +4.56 ms (+21%) [unlit_frag]
- normal mapping: +1.64 ms (+8%) [no_normalmap]
- specular: +0.54 ms (+2%) [no_specular]
- terrain layers 2-5: +2.25 ms (+10%) [terrain_1layer]
- texture fetch bandwidth: +1.14 ms (+5%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.59 ms (+3%) [tex_lod_bias]
- point lights (T-P3): -0.01 ms (-0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +4.52 ms (+21%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +9.12 ms (+42%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.02 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.46 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +2.56 ms saved (+12%) [mesh_lod_off]
- run-1 timing method vs clean: 27.79 vs 21.70 ms (+6.09 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.08 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_overlook

Pose [17500, -53500, 4600] yaw 30.0 pitch -15.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 78050/81920 KB, main 24350/32768 KB; textures 581 (no mips 0, in main 44), meshes in main 37.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 25.53 | 0.04 | 0.00 | 100 | 31.83 | 6.18 | 1201 | 443229 | 22 | 373 | 0 | 0 |
| baseline_run1 | 27.00 | 0.05 | 1.47 | 106 | 33.41 | 6.25 | 1201 | 443229 | 22 | 373 | 0 | 0 |
| clear_only | 1.06 | 0.02 | -24.47 | 4 | 4.58 | 3.39 | 0 | 0 | 2 | 0 | 1201 | 0 |
| flat_frag | 16.72 | 0.01 | -8.81 | 65 | 22.40 | 5.54 | 1201 | 443229 | 22 | 0 | 0 | 0 |
| half_res_viewport | 21.07 | 0.01 | -4.47 | 83 | 27.51 | 6.26 | 1201 | 443229 | 22 | 373 | 0 | 0 |
| flat_half_res | 16.13 | 0.01 | -9.40 | 63 | 21.76 | 5.49 | 1201 | 443229 | 22 | 0 | 0 | 0 |
| no_discard | 20.03 | 0.02 | -5.50 | 78 | 26.36 | 6.16 | 1201 | 443229 | 22 | 373 | 0 | 0 |
| unlit_frag | 20.45 | 0.03 | -5.08 | 80 | 26.54 | 5.94 | 1201 | 443229 | 22 | 126 | 0 | 0 |
| no_normalmap | 23.41 | 0.05 | -2.12 | 92 | 29.65 | 6.07 | 1201 | 443229 | 20 | 326 | 0 | 0 |
| no_specular | 24.87 | 0.01 | -0.66 | 97 | 31.18 | 6.16 | 1201 | 443229 | 21 | 373 | 0 | 0 |
| terrain_1layer | 23.13 | 0.04 | -2.40 | 91 | 29.39 | 6.10 | 1201 | 443229 | 22 | 185 | 0 | 0 |
| terrain_off | 22.57 | 0.00 | -2.96 | 88 | 28.56 | 5.83 | 1074 | 378205 | 21 | 169 | 127 | 0 |
| statics_off | 14.43 | 0.01 | -11.10 | 57 | 18.81 | 4.21 | 264 | 244075 | 18 | 260 | 937 | 0 |
| actors_off | 24.72 | 0.02 | -0.81 | 97 | 31.03 | 6.14 | 1178 | 428126 | 18 | 352 | 23 | 0 |
| lod_off | 21.52 | 0.06 | -4.01 | 84 | 27.84 | 6.17 | 1176 | 288433 | 21 | 349 | 25 | 0 |
| treelod_off | 23.96 | 0.03 | -1.57 | 94 | 30.30 | 6.19 | 1134 | 438147 | 21 | 372 | 67 | 0 |
| grass_off | 25.50 | 0.07 | -0.03 | 100 | 32.00 | 6.33 | 1199 | 443175 | 21 | 371 | 2 | 0 |
| water_off | 25.36 | 0.03 | -0.17 | 99 | 31.94 | 6.50 | 1188 | 442135 | 19 | 372 | 13 | 0 |
| sky_off | 24.82 | 0.01 | -0.71 | 97 | 31.28 | 6.31 | 1200 | 441885 | 21 | 371 | 1 | 0 |
| blended_off | 25.27 | 0.01 | -0.26 | 99 | 31.70 | 6.27 | 1189 | 440549 | 18 | 359 | 12 | 0 |
| discard_off | 17.50 | 0.02 | -8.03 | 69 | 22.92 | 5.26 | 729 | 352217 | 16 | 331 | 472 | 0 |
| tex_tiny | 24.24 | 0.03 | -1.29 | 95 | 30.73 | 6.33 | 1201 | 443229 | 22 | 5 | 0 | 0 |
| tex_lod_bias | 24.53 | 0.03 | -1.00 | 96 | 30.93 | 6.26 | 1201 | 443229 | 22 | 373 | 0 | 0 |
| depth_store | 25.75 | 0.00 | 0.22 | 101 | 32.17 | 6.24 | 1201 | 443229 | 22 | 373 | 0 | 32640 |
| no_point_lights | 25.50 | 0.02 | -0.03 | 100 | 31.89 | 6.24 | 1201 | 443229 | 22 | 373 | 0 | 0 |
| no_point_lights_unlit | 20.43 | 0.01 | -5.11 | 80 | 26.45 | 5.86 | 1201 | 443229 | 22 | 126 | 0 | 0 |
| flat_no_blend | 16.53 | 0.00 | -9.00 | 65 | 22.13 | 5.46 | 1189 | 440549 | 18 | 0 | 12 | 0 |
| pl_framewide | 25.51 | 0.03 | -0.03 | 100 | 31.93 | 6.24 | 1201 | 443229 | 22 | 373 | 0 | 0 |
| terrain_rowmajor | 25.91 | 0.03 | 0.38 | 101 | 32.35 | 6.29 | 1201 | 443229 | 22 | 373 | 0 | 0 |
| mesh_lod_off | 28.41 | 0.01 | 2.88 | 111 | 33.50 | 4.92 | 1203 | 571216 | 22 | 373 | 0 | 0 |
| baseline_end | 25.53 | 0.03 | 0.00 | 100 | 31.86 | 6.15 | 1201 | 443229 | 22 | 373 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.06 ms (4%)
- fragment shading (baseline - flat_frag): 8.81 ms (35%); vertex + raster + HSR floor 16.72 ms
- pixel-proportional work from the 1/4-area viewport: 5.95 ms (23%), rest 19.58 ms
- vertex-bound floor (flat_half_res - clear_only): 15.07 ms
- terrain: +2.96 ms (+12%) [terrain_off]
- full-detail statics: +11.10 ms (+43%) [statics_off]
- actors: +0.81 ms (+3%) [actors_off]
- object LOD: +4.01 ms (+16%) [lod_off]
- tree LOD cards: +1.57 ms (+6%) [treelod_off]
- grass: +0.03 ms (+0%) [grass_off]
- water: +0.17 ms (+1%) [water_off]
- sky + clouds: +0.71 ms (+3%) [sky_off]
- blended (effects): +0.26 ms (+1%) [blended_off]
- all alpha-tested draws: +8.03 ms (+31%) [discard_off]
- discard instruction (vs opaque): +5.50 ms (+22%) [no_discard]
- lighting/fog/grade in lit fragment programs: +5.08 ms (+20%) [unlit_frag]
- normal mapping: +2.12 ms (+8%) [no_normalmap]
- specular: +0.66 ms (+3%) [no_specular]
- terrain layers 2-5: +2.40 ms (+9%) [terrain_1layer]
- texture fetch bandwidth: +1.29 ms (+5%) [tex_tiny]
- fine mips (coarse LOD bias saves): +1.00 ms (+4%) [tex_lod_bias]
- point lights (T-P3): +0.03 ms (+0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +5.11 ms (+20%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +9.00 ms (+35%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): -0.03 ms saved (-0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.38 ms saved (+1%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +2.88 ms saved (+11%) [mesh_lod_off]
- run-1 timing method vs clean: 27.00 vs 25.53 ms (+1.47 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.00 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_inn

Pose [-285, -168, 118] yaw -60.0 pitch -5.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 75129/81920 KB, main 24234/32768 KB; textures 647 (no mips 0, in main 49), meshes in main 32.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 16.88 | 0.01 | 0.00 | 100 | 19.68 | 2.64 | 438 | 110654 | 26 | 215 | 0 | 0 |
| baseline_run1 | 30.60 | 0.00 | 13.72 | 181 | 33.40 | 2.65 | 438 | 110654 | 26 | 215 | 0 | 0 |
| clear_only | 1.05 | 0.01 | -15.83 | 6 | 2.67 | 1.47 | 0 | 0 | 2 | 0 | 438 | 0 |
| flat_frag | 7.43 | 0.01 | -9.44 | 44 | 9.97 | 2.38 | 438 | 110654 | 26 | 0 | 0 | 0 |
| half_res_viewport | 11.34 | 0.03 | -5.54 | 67 | 14.23 | 2.72 | 438 | 110654 | 26 | 215 | 0 | 0 |
| flat_half_res | 6.97 | 0.02 | -9.91 | 41 | 9.49 | 2.38 | 438 | 110654 | 26 | 0 | 0 | 0 |
| no_discard | 12.81 | 0.02 | -4.07 | 76 | 15.63 | 2.67 | 438 | 110654 | 26 | 215 | 0 | 0 |
| unlit_frag | 8.84 | 0.00 | -8.04 | 52 | 11.56 | 2.57 | 438 | 110654 | 26 | 125 | 0 | 0 |
| no_normalmap | 9.63 | 0.00 | -7.25 | 57 | 12.34 | 2.58 | 438 | 110654 | 25 | 125 | 0 | 0 |
| no_specular | 16.75 | 0.00 | -0.12 | 99 | 19.57 | 2.66 | 438 | 110654 | 25 | 215 | 0 | 0 |
| terrain_1layer | 16.89 | 0.06 | 0.01 | 100 | 19.76 | 2.70 | 438 | 110654 | 26 | 215 | 0 | 0 |
| terrain_off | 16.92 | 0.01 | 0.05 | 100 | 19.75 | 2.68 | 438 | 110654 | 26 | 215 | 0 | 0 |
| statics_off | 8.58 | 0.01 | -8.30 | 51 | 10.50 | 1.77 | 77 | 34344 | 18 | 59 | 361 | 0 |
| actors_off | 15.41 | 0.01 | -1.47 | 91 | 18.04 | 2.47 | 378 | 77542 | 20 | 170 | 60 | 0 |
| lod_off | 16.88 | 0.01 | 0.00 | 100 | 19.73 | 2.69 | 438 | 110654 | 26 | 215 | 0 | 0 |
| treelod_off | 16.91 | 0.03 | 0.03 | 100 | 19.75 | 2.68 | 438 | 110654 | 26 | 215 | 0 | 0 |
| grass_off | 16.87 | 0.02 | -0.01 | 100 | 19.72 | 2.69 | 438 | 110654 | 26 | 215 | 0 | 0 |
| water_off | 16.89 | 0.01 | 0.02 | 100 | 19.75 | 2.69 | 438 | 110654 | 26 | 215 | 0 | 0 |
| sky_off | 16.89 | 0.01 | 0.02 | 100 | 19.74 | 2.69 | 438 | 110654 | 26 | 215 | 0 | 0 |
| blended_off | 14.94 | 0.01 | -1.94 | 89 | 17.64 | 2.54 | 401 | 105558 | 12 | 177 | 37 | 0 |
| discard_off | 14.73 | 0.05 | -2.14 | 87 | 17.46 | 2.55 | 393 | 96815 | 21 | 198 | 45 | 0 |
| tex_tiny | 16.50 | 0.00 | -0.38 | 98 | 19.31 | 2.67 | 438 | 110654 | 26 | 2 | 0 | 0 |
| tex_lod_bias | 16.89 | 0.01 | 0.01 | 100 | 19.74 | 2.69 | 438 | 110654 | 26 | 215 | 0 | 0 |
| depth_store | 17.07 | 0.01 | 0.19 | 101 | 19.91 | 2.69 | 438 | 110654 | 26 | 215 | 0 | 32640 |
| no_point_lights | 11.82 | 0.01 | -5.06 | 70 | 14.40 | 2.44 | 438 | 110654 | 24 | 185 | 0 | 0 |
| no_point_lights_unlit | 7.22 | 0.01 | -9.66 | 43 | 9.66 | 2.28 | 438 | 110654 | 24 | 109 | 0 | 0 |
| flat_no_blend | 6.98 | 0.02 | -9.90 | 41 | 9.41 | 2.27 | 401 | 105558 | 12 | 0 | 37 | 0 |
| pl_framewide | 17.33 | 0.02 | 0.45 | 103 | 19.89 | 2.40 | 438 | 110654 | 23 | 183 | 0 | 0 |
| terrain_rowmajor | 16.90 | 0.03 | 0.03 | 100 | 19.80 | 2.71 | 438 | 110654 | 26 | 215 | 0 | 0 |
| mesh_lod_off | 17.94 | 0.04 | 1.07 | 106 | 20.28 | 2.16 | 438 | 152840 | 26 | 215 | 0 | 0 |
| baseline_end | 16.88 | 0.04 | 0.00 | 100 | 19.68 | 2.65 | 438 | 110654 | 26 | 215 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (6%)
- fragment shading (baseline - flat_frag): 9.44 ms (56%); vertex + raster + HSR floor 7.43 ms
- pixel-proportional work from the 1/4-area viewport: 7.39 ms (44%), rest 9.49 ms
- vertex-bound floor (flat_half_res - clear_only): 5.92 ms
- terrain: -0.05 ms (-0%) [terrain_off]
- full-detail statics: +8.30 ms (+49%) [statics_off]
- actors: +1.47 ms (+9%) [actors_off]
- object LOD: +0.00 ms (+0%) [lod_off]
- tree LOD cards: -0.03 ms (-0%) [treelod_off]
- grass: +0.01 ms (+0%) [grass_off]
- water: -0.02 ms (-0%) [water_off]
- sky + clouds: -0.02 ms (-0%) [sky_off]
- blended (effects): +1.94 ms (+11%) [blended_off]
- all alpha-tested draws: +2.14 ms (+13%) [discard_off]
- discard instruction (vs opaque): +4.07 ms (+24%) [no_discard]
- lighting/fog/grade in lit fragment programs: +8.04 ms (+48%) [unlit_frag]
- normal mapping: +7.25 ms (+43%) [no_normalmap]
- specular: +0.12 ms (+1%) [no_specular]
- terrain layers 2-5: -0.01 ms (-0%) [terrain_1layer]
- texture fetch bandwidth: +0.38 ms (+2%) [tex_tiny]
- fine mips (coarse LOD bias saves): -0.01 ms (-0%) [tex_lod_bias]
- point lights (T-P3): +5.06 ms (+30%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +9.66 ms (+57%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +9.90 ms (+59%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.45 ms saved (+3%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.03 ms saved (+0%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +1.07 ms saved (+6%) [mesh_lod_off]
- run-1 timing method vs clean: 30.60 vs 16.88 ms (+13.72 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.00 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## Summary

| pose | baseline ms | floor ms | fragment ms | pixel-proportional ms |
|---|---:|---:|---:|---:|
| riverwood_bridge | 41.15 | 1.06 | 9.76 | 17.41 |
| whiterun_vista | 22.24 | 1.05 | 8.55 | 5.20 |
| meadow_grass | 21.70 | 1.05 | 9.02 | 7.14 |
| riverwood_overlook | 25.53 | 1.06 | 8.81 | 5.95 |
| riverwood_inn | 16.88 | 1.05 | 9.44 | 7.39 |
