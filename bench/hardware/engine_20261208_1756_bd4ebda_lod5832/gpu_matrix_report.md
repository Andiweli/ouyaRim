# GPU attribution matrix

Label: **HARDWARE**; build bd4ebda; 310 rows.

Samples per row 16, warm-up 6 frames, passes 2, run time 273.6 s.

GPU time = sampled frame, sceGxmEndScene -> fragment done, median per row, then median over passes (`clean` timing: vblank 0, display queue drained, GPU idle at scene start). Scene = sceGxmBeginScene -> done (includes vertex work overlapped with CPU submission). Spread = max - min over passes.


## riverwood_bridge

Pose [21600, -45600, -3] yaw 20.0 pitch 0.0 hour 12.0, settled at frame 153. GPU memory: CDRAM 75473/81920 KB, main 23336/32768 KB; textures 520 (no mips 0, in main 56), meshes in main 26.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 41.34 | 0.01 | 0.00 | 100 | 51.66 | 10.12 | 1859 | 683033 | 47 | 718 | 0 | 32640 |
| baseline_run1 | 41.37 | 0.00 | 0.03 | 100 | 51.74 | 10.19 | 1859 | 683033 | 47 | 718 | 0 | 32640 |
| clear_only | 1.05 | 0.00 | -40.28 | 3 | 7.28 | 6.06 | 0 | 0 | 2 | 0 | 1859 | 0 |
| flat_frag | 31.74 | 0.01 | -9.60 | 77 | 41.02 | 9.04 | 1859 | 683033 | 39 | 0 | 0 | 32640 |
| half_res_viewport | 27.81 | 0.02 | -13.53 | 67 | 38.32 | 10.36 | 1859 | 683033 | 47 | 718 | 0 | 0 |
| flat_half_res | 23.39 | 0.01 | -17.95 | 57 | 32.60 | 9.06 | 1859 | 683033 | 39 | 0 | 0 | 0 |
| no_discard | 34.87 | 0.05 | -6.47 | 84 | 45.21 | 10.17 | 1859 | 683033 | 47 | 718 | 0 | 32640 |
| unlit_frag | 35.88 | 0.13 | -5.45 | 87 | 45.78 | 9.73 | 1859 | 683033 | 47 | 259 | 0 | 32640 |
| no_normalmap | 34.41 | 0.08 | -6.93 | 83 | 44.61 | 10.07 | 1859 | 683033 | 46 | 640 | 0 | 32640 |
| no_specular | 41.55 | 0.00 | 0.21 | 101 | 51.98 | 10.29 | 1859 | 683033 | 46 | 718 | 0 | 32640 |
| terrain_1layer | 41.08 | 0.06 | -0.26 | 99 | 51.27 | 10.01 | 1859 | 683033 | 47 | 349 | 0 | 32640 |
| terrain_off | 38.40 | 0.08 | -2.94 | 93 | 48.16 | 9.57 | 1661 | 581657 | 46 | 332 | 198 | 32640 |
| statics_off | 16.63 | 0.01 | -24.70 | 40 | 24.22 | 7.42 | 402 | 306453 | 30 | 545 | 1457 | 0 |
| actors_off | 39.89 | 0.08 | -1.44 | 97 | 50.18 | 10.09 | 1814 | 654202 | 42 | 681 | 45 | 32640 |
| lod_off | 31.96 | 0.03 | -9.38 | 77 | 42.30 | 10.18 | 1828 | 532084 | 46 | 694 | 31 | 0 |
| treelod_off | 40.91 | 0.12 | -0.43 | 99 | 51.30 | 10.20 | 1830 | 678875 | 46 | 717 | 29 | 32640 |
| grass_off | 41.36 | 0.11 | 0.03 | 100 | 51.84 | 10.31 | 1859 | 683033 | 47 | 718 | 0 | 32640 |
| water_off | 41.18 | 0.08 | -0.16 | 100 | 51.60 | 10.26 | 1842 | 681195 | 46 | 715 | 17 | 32640 |
| sky_off | 40.90 | 0.05 | -0.44 | 99 | 51.41 | 10.30 | 1858 | 681689 | 46 | 716 | 1 | 32640 |
| blended_off | 39.22 | 0.04 | -2.12 | 95 | 49.33 | 9.93 | 1760 | 660969 | 19 | 589 | 99 | 32640 |
| discard_off | 22.37 | 0.04 | -18.97 | 54 | 31.51 | 8.96 | 1175 | 521250 | 41 | 668 | 684 | 0 |
| tex_tiny | 40.45 | 0.01 | -0.88 | 98 | 50.87 | 10.26 | 1859 | 683033 | 47 | 5 | 0 | 32640 |
| tex_lod_bias | 41.01 | 0.06 | -0.32 | 99 | 51.48 | 10.29 | 1859 | 683033 | 47 | 718 | 0 | 32640 |
| depth_store | 42.20 | 0.04 | 0.86 | 102 | 52.79 | 10.43 | 1859 | 683033 | 47 | 718 | 0 | 32640 |
| no_point_lights | 39.44 | 0.00 | -1.89 | 95 | 48.99 | 9.40 | 1859 | 683033 | 44 | 707 | 0 | 32640 |
| no_point_lights_unlit | 34.90 | 0.07 | -6.44 | 84 | 43.88 | 8.80 | 1859 | 683033 | 44 | 252 | 0 | 32640 |
| flat_no_blend | 29.96 | 0.03 | -11.37 | 72 | 38.98 | 8.83 | 1760 | 660969 | 19 | 0 | 99 | 32640 |
| pl_framewide | 53.48 | 0.04 | 12.14 | 129 | 63.23 | 9.58 | 1859 | 683033 | 43 | 703 | 0 | 32640 |
| terrain_rowmajor | 42.19 | 0.02 | 0.85 | 102 | 52.73 | 10.34 | 1859 | 683033 | 47 | 718 | 0 | 32640 |
| mesh_lod_off | 47.87 | 0.03 | 6.53 | 116 | 56.61 | 8.54 | 1860 | 886118 | 47 | 718 | 0 | 32640 |
| baseline_end | 41.40 | 0.02 | 0.06 | 100 | 51.71 | 10.11 | 1859 | 683033 | 47 | 718 | 0 | 32640 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (3%)
- fragment shading (baseline - flat_frag): 9.60 ms (23%); vertex + raster + HSR floor 31.74 ms
- pixel-proportional work from the 1/4-area viewport: 18.04 ms (44%), rest 23.30 ms
- vertex-bound floor (flat_half_res - clear_only): 22.33 ms
- terrain: +2.94 ms (+7%) [terrain_off]
- full-detail statics: +24.70 ms (+60%) [statics_off]
- actors: +1.44 ms (+3%) [actors_off]
- object LOD: +9.38 ms (+23%) [lod_off]
- tree LOD cards: +0.43 ms (+1%) [treelod_off]
- grass: -0.03 ms (-0%) [grass_off]
- water: +0.16 ms (+0%) [water_off]
- sky + clouds: +0.44 ms (+1%) [sky_off]
- blended (effects): +2.12 ms (+5%) [blended_off]
- all alpha-tested draws: +18.97 ms (+46%) [discard_off]
- discard instruction (vs opaque): +6.47 ms (+16%) [no_discard]
- lighting/fog/grade in lit fragment programs: +5.45 ms (+13%) [unlit_frag]
- normal mapping: +6.93 ms (+17%) [no_normalmap]
- specular: -0.21 ms (-1%) [no_specular]
- terrain layers 2-5: +0.26 ms (+1%) [terrain_1layer]
- texture fetch bandwidth: +0.88 ms (+2%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.32 ms (+1%) [tex_lod_bias]
- point lights (T-P3): +1.89 ms (+5%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +6.44 ms (+16%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +11.37 ms (+28%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +12.14 ms saved (+29%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.85 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +6.53 ms saved (+16%) [mesh_lod_off]
- run-1 timing method vs clean: 41.37 vs 41.34 ms (+0.03 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.06 ms
- partial-render probe: baseline 32640 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## whiterun_vista

Pose [24500, -30500, 1600] yaw -15.0 pitch -6.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 75657/81920 KB, main 23336/32768 KB; textures 520 (no mips 0, in main 56), meshes in main 26.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 22.15 | 0.06 | 0.00 | 100 | 25.81 | 3.49 | 669 | 390429 | 18 | 472 | 0 | 0 |
| baseline_run1 | 29.79 | 0.03 | 7.64 | 134 | 33.42 | 3.46 | 669 | 390429 | 18 | 472 | 0 | 0 |
| clear_only | 1.05 | 0.00 | -21.11 | 5 | 2.98 | 1.78 | 0 | 0 | 2 | 0 | 669 | 0 |
| flat_frag | 13.64 | 0.02 | -8.52 | 62 | 16.76 | 2.97 | 669 | 390429 | 18 | 0 | 0 | 0 |
| half_res_viewport | 18.29 | 0.04 | -3.86 | 83 | 22.04 | 3.57 | 669 | 390429 | 18 | 472 | 0 | 0 |
| flat_half_res | 13.47 | 0.04 | -8.68 | 61 | 16.62 | 2.97 | 669 | 390429 | 18 | 0 | 0 | 0 |
| no_discard | 17.14 | 0.01 | -5.01 | 77 | 20.80 | 3.52 | 669 | 390429 | 18 | 472 | 0 | 0 |
| unlit_frag | 18.56 | 0.00 | -3.59 | 84 | 21.96 | 3.22 | 669 | 390429 | 18 | 79 | 0 | 0 |
| no_normalmap | 21.41 | 0.07 | -0.74 | 97 | 25.11 | 3.50 | 669 | 390429 | 16 | 446 | 0 | 0 |
| no_specular | 22.15 | 0.06 | -0.01 | 100 | 25.83 | 3.54 | 669 | 390429 | 17 | 472 | 0 | 0 |
| terrain_1layer | 20.62 | 0.03 | -1.54 | 93 | 24.06 | 3.28 | 669 | 390429 | 18 | 114 | 0 | 0 |
| terrain_off | 16.85 | 0.00 | -5.30 | 76 | 19.86 | 2.82 | 459 | 282909 | 17 | 100 | 210 | 0 |
| statics_off | 14.92 | 0.02 | -7.24 | 67 | 17.91 | 2.83 | 301 | 248126 | 14 | 419 | 368 | 0 |
| actors_off | 21.63 | 0.02 | -0.52 | 98 | 25.25 | 3.46 | 646 | 375326 | 14 | 451 | 23 | 0 |
| lod_off | 19.56 | 0.05 | -2.59 | 88 | 23.26 | 3.51 | 649 | 271676 | 17 | 454 | 20 | 0 |
| treelod_off | 21.45 | 0.06 | -0.70 | 97 | 25.07 | 3.47 | 636 | 387225 | 17 | 471 | 33 | 0 |
| grass_off | 22.22 | 0.09 | 0.07 | 100 | 25.91 | 3.54 | 664 | 390039 | 17 | 470 | 5 | 0 |
| water_off | 22.17 | 0.03 | 0.01 | 100 | 25.87 | 3.53 | 664 | 389935 | 17 | 471 | 5 | 0 |
| sky_off | 20.16 | 0.06 | -1.99 | 91 | 23.88 | 3.54 | 668 | 389085 | 17 | 470 | 1 | 0 |
| blended_off | 22.03 | 0.06 | -0.12 | 99 | 25.71 | 3.51 | 658 | 387850 | 15 | 460 | 11 | 0 |
| discard_off | 15.70 | 0.01 | -6.46 | 71 | 18.99 | 3.16 | 478 | 327045 | 13 | 449 | 191 | 0 |
| tex_tiny | 21.36 | 0.08 | -0.79 | 96 | 24.98 | 3.47 | 669 | 390429 | 18 | 5 | 0 | 0 |
| tex_lod_bias | 21.85 | 0.04 | -0.30 | 99 | 25.59 | 3.55 | 669 | 390429 | 18 | 472 | 0 | 0 |
| depth_store | 22.37 | 0.01 | 0.21 | 101 | 26.08 | 3.55 | 669 | 390429 | 18 | 472 | 0 | 32640 |
| no_point_lights | 22.19 | 0.01 | 0.03 | 100 | 25.90 | 3.56 | 669 | 390429 | 18 | 472 | 0 | 0 |
| no_point_lights_unlit | 18.60 | 0.05 | -3.56 | 84 | 21.98 | 3.23 | 669 | 390429 | 18 | 79 | 0 | 0 |
| flat_no_blend | 13.50 | 0.01 | -8.65 | 61 | 16.63 | 2.97 | 658 | 387850 | 15 | 0 | 11 | 0 |
| pl_framewide | 22.18 | 0.01 | 0.02 | 100 | 25.95 | 3.61 | 669 | 390429 | 18 | 472 | 0 | 0 |
| terrain_rowmajor | 22.84 | 0.01 | 0.68 | 103 | 26.61 | 3.60 | 669 | 390429 | 18 | 472 | 0 | 0 |
| mesh_lod_off | 23.15 | 0.07 | 0.99 | 104 | 26.45 | 3.13 | 669 | 431081 | 18 | 472 | 0 | 0 |
| baseline_end | 22.16 | 0.01 | 0.01 | 100 | 25.84 | 3.50 | 669 | 390429 | 18 | 472 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (5%)
- fragment shading (baseline - flat_frag): 8.52 ms (38%); vertex + raster + HSR floor 13.64 ms
- pixel-proportional work from the 1/4-area viewport: 5.15 ms (23%), rest 17.01 ms
- vertex-bound floor (flat_half_res - clear_only): 12.43 ms
- terrain: +5.30 ms (+24%) [terrain_off]
- full-detail statics: +7.24 ms (+33%) [statics_off]
- actors: +0.52 ms (+2%) [actors_off]
- object LOD: +2.59 ms (+12%) [lod_off]
- tree LOD cards: +0.70 ms (+3%) [treelod_off]
- grass: -0.07 ms (-0%) [grass_off]
- water: -0.01 ms (-0%) [water_off]
- sky + clouds: +1.99 ms (+9%) [sky_off]
- blended (effects): +0.12 ms (+1%) [blended_off]
- all alpha-tested draws: +6.46 ms (+29%) [discard_off]
- discard instruction (vs opaque): +5.01 ms (+23%) [no_discard]
- lighting/fog/grade in lit fragment programs: +3.59 ms (+16%) [unlit_frag]
- normal mapping: +0.74 ms (+3%) [no_normalmap]
- specular: +0.01 ms (+0%) [no_specular]
- terrain layers 2-5: +1.54 ms (+7%) [terrain_1layer]
- texture fetch bandwidth: +0.79 ms (+4%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.30 ms (+1%) [tex_lod_bias]
- point lights (T-P3): -0.03 ms (-0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +3.56 ms (+16%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +8.65 ms (+39%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.02 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.68 ms saved (+3%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +0.99 ms saved (+4%) [mesh_lod_off]
- run-1 timing method vs clean: 29.79 vs 22.15 ms (+7.64 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.01 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## meadow_grass

Pose [14336, -22528, -3280] yaw 0.0 pitch -8.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 76685/81920 KB, main 22454/32768 KB; textures 538 (no mips 0, in main 50), meshes in main 26.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 21.81 | 0.01 | 0.00 | 100 | 27.35 | 5.36 | 1060 | 314923 | 22 | 412 | 0 | 0 |
| baseline_run1 | 27.86 | 0.12 | 6.05 | 128 | 33.38 | 5.36 | 1060 | 314923 | 22 | 412 | 0 | 0 |
| clear_only | 1.05 | 0.00 | -20.75 | 5 | 4.11 | 2.92 | 0 | 0 | 2 | 0 | 1060 | 0 |
| flat_frag | 12.82 | 0.06 | -8.99 | 59 | 17.66 | 4.69 | 1060 | 314923 | 20 | 0 | 0 | 0 |
| half_res_viewport | 16.24 | 0.01 | -5.57 | 74 | 21.86 | 5.47 | 1060 | 314923 | 22 | 412 | 0 | 0 |
| flat_half_res | 11.92 | 0.11 | -9.88 | 55 | 16.80 | 4.71 | 1060 | 314923 | 20 | 0 | 0 | 0 |
| no_discard | 16.27 | 0.00 | -5.54 | 75 | 21.84 | 5.40 | 1060 | 314923 | 22 | 412 | 0 | 0 |
| unlit_frag | 17.28 | 0.01 | -4.52 | 79 | 22.52 | 5.07 | 1060 | 314923 | 22 | 139 | 0 | 0 |
| no_normalmap | 20.16 | 0.01 | -1.64 | 92 | 25.58 | 5.27 | 1060 | 314923 | 20 | 351 | 0 | 0 |
| no_specular | 21.28 | 0.01 | -0.53 | 98 | 26.83 | 5.39 | 1060 | 314923 | 21 | 412 | 0 | 0 |
| terrain_1layer | 19.61 | 0.08 | -2.20 | 90 | 25.05 | 5.29 | 1060 | 314923 | 22 | 209 | 0 | 0 |
| terrain_off | 18.80 | 0.01 | -3.00 | 86 | 23.97 | 5.03 | 939 | 252971 | 21 | 198 | 121 | 0 |
| statics_off | 13.86 | 0.01 | -7.94 | 64 | 17.70 | 3.68 | 212 | 188842 | 18 | 268 | 848 | 0 |
| actors_off | 21.16 | 0.06 | -0.65 | 97 | 26.63 | 5.34 | 1035 | 295590 | 18 | 390 | 25 | 0 |
| lod_off | 19.26 | 0.01 | -2.54 | 88 | 24.84 | 5.41 | 1044 | 222155 | 21 | 394 | 16 | 0 |
| treelod_off | 21.24 | 0.03 | -0.57 | 97 | 26.78 | 5.36 | 1035 | 311205 | 21 | 411 | 25 | 0 |
| grass_off | 20.26 | 0.05 | -1.54 | 93 | 25.82 | 5.41 | 1048 | 306537 | 21 | 409 | 12 | 0 |
| water_off | 21.81 | 0.00 | 0.00 | 100 | 27.43 | 5.44 | 1053 | 314299 | 19 | 411 | 7 | 0 |
| sky_off | 20.42 | 0.05 | -1.38 | 94 | 26.02 | 5.47 | 1059 | 313579 | 21 | 410 | 1 | 0 |
| blended_off | 21.68 | 0.04 | -0.12 | 99 | 27.29 | 5.41 | 1048 | 312945 | 17 | 395 | 12 | 0 |
| discard_off | 14.85 | 0.02 | -6.96 | 68 | 19.79 | 4.80 | 736 | 254525 | 17 | 366 | 324 | 0 |
| tex_tiny | 20.64 | 0.11 | -1.17 | 95 | 26.32 | 5.51 | 1060 | 314923 | 22 | 5 | 0 | 0 |
| tex_lod_bias | 21.28 | 0.07 | -0.53 | 98 | 26.89 | 5.49 | 1060 | 314923 | 22 | 412 | 0 | 0 |
| depth_store | 22.11 | 0.03 | 0.30 | 101 | 27.74 | 5.46 | 1060 | 314923 | 22 | 412 | 0 | 32640 |
| no_point_lights | 21.79 | 0.01 | -0.01 | 100 | 27.48 | 5.50 | 1060 | 314923 | 22 | 412 | 0 | 0 |
| no_point_lights_unlit | 17.25 | 0.00 | -4.56 | 79 | 22.49 | 5.07 | 1060 | 314923 | 22 | 139 | 0 | 0 |
| flat_no_blend | 12.70 | 0.03 | -9.11 | 58 | 17.53 | 4.65 | 1048 | 312945 | 17 | 0 | 12 | 0 |
| pl_framewide | 21.84 | 0.05 | 0.03 | 100 | 27.45 | 5.45 | 1060 | 314923 | 22 | 412 | 0 | 0 |
| terrain_rowmajor | 22.17 | 0.03 | 0.36 | 102 | 27.78 | 5.46 | 1060 | 314923 | 22 | 412 | 0 | 0 |
| mesh_lod_off | 24.26 | 0.04 | 2.45 | 111 | 28.72 | 4.31 | 1064 | 426209 | 22 | 413 | 0 | 0 |
| baseline_end | 21.78 | 0.10 | -0.02 | 100 | 27.29 | 5.34 | 1060 | 314923 | 22 | 412 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (5%)
- fragment shading (baseline - flat_frag): 8.99 ms (41%); vertex + raster + HSR floor 12.82 ms
- pixel-proportional work from the 1/4-area viewport: 7.42 ms (34%), rest 14.38 ms
- vertex-bound floor (flat_half_res - clear_only): 10.87 ms
- terrain: +3.00 ms (+14%) [terrain_off]
- full-detail statics: +7.94 ms (+36%) [statics_off]
- actors: +0.65 ms (+3%) [actors_off]
- object LOD: +2.54 ms (+12%) [lod_off]
- tree LOD cards: +0.57 ms (+3%) [treelod_off]
- grass: +1.54 ms (+7%) [grass_off]
- water: -0.00 ms (-0%) [water_off]
- sky + clouds: +1.38 ms (+6%) [sky_off]
- blended (effects): +0.12 ms (+1%) [blended_off]
- all alpha-tested draws: +6.96 ms (+32%) [discard_off]
- discard instruction (vs opaque): +5.54 ms (+25%) [no_discard]
- lighting/fog/grade in lit fragment programs: +4.52 ms (+21%) [unlit_frag]
- normal mapping: +1.64 ms (+8%) [no_normalmap]
- specular: +0.53 ms (+2%) [no_specular]
- terrain layers 2-5: +2.20 ms (+10%) [terrain_1layer]
- texture fetch bandwidth: +1.17 ms (+5%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.53 ms (+2%) [tex_lod_bias]
- point lights (T-P3): +0.01 ms (+0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +4.56 ms (+21%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +9.11 ms (+42%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.03 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.36 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +2.45 ms saved (+11%) [mesh_lod_off]
- run-1 timing method vs clean: 27.86 vs 21.81 ms (+6.05 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.02 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_overlook

Pose [17500, -53500, 4600] yaw 30.0 pitch -15.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 78053/81920 KB, main 23913/32768 KB; textures 576 (no mips 0, in main 49), meshes in main 30.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 25.34 | 0.01 | 0.00 | 100 | 31.52 | 6.01 | 1201 | 443229 | 22 | 377 | 0 | 0 |
| baseline_run1 | 27.16 | 0.01 | 1.82 | 107 | 33.37 | 6.06 | 1201 | 443229 | 22 | 377 | 0 | 0 |
| clear_only | 1.05 | 0.00 | -24.29 | 4 | 4.60 | 3.41 | 0 | 0 | 2 | 0 | 1201 | 0 |
| flat_frag | 16.62 | 0.01 | -8.73 | 66 | 22.10 | 5.32 | 1201 | 443229 | 22 | 0 | 0 | 0 |
| half_res_viewport | 20.94 | 0.15 | -4.40 | 83 | 27.20 | 6.11 | 1201 | 443229 | 22 | 377 | 0 | 0 |
| flat_half_res | 16.04 | 0.03 | -9.30 | 63 | 21.52 | 5.33 | 1201 | 443229 | 22 | 0 | 0 | 0 |
| no_discard | 20.03 | 0.01 | -5.32 | 79 | 26.21 | 6.02 | 1201 | 443229 | 22 | 377 | 0 | 0 |
| unlit_frag | 20.29 | 0.03 | -5.06 | 80 | 26.21 | 5.77 | 1201 | 443229 | 22 | 126 | 0 | 0 |
| no_normalmap | 23.32 | 0.01 | -2.02 | 92 | 29.39 | 5.90 | 1201 | 443229 | 20 | 330 | 0 | 0 |
| no_specular | 24.79 | 0.01 | -0.56 | 98 | 30.98 | 6.04 | 1201 | 443229 | 21 | 377 | 0 | 0 |
| terrain_1layer | 23.02 | 0.03 | -2.33 | 91 | 29.09 | 5.93 | 1201 | 443229 | 22 | 185 | 0 | 0 |
| terrain_off | 22.41 | 0.02 | -2.93 | 88 | 28.29 | 5.70 | 1074 | 378205 | 21 | 169 | 127 | 0 |
| statics_off | 14.38 | 0.02 | -10.97 | 57 | 18.75 | 4.24 | 264 | 244075 | 18 | 264 | 937 | 0 |
| actors_off | 24.75 | 0.04 | -0.60 | 98 | 30.98 | 6.08 | 1178 | 428126 | 18 | 356 | 23 | 0 |
| lod_off | 21.39 | 0.05 | -3.95 | 84 | 27.67 | 6.11 | 1176 | 288433 | 21 | 353 | 25 | 0 |
| treelod_off | 23.95 | 0.00 | -1.40 | 94 | 30.22 | 6.09 | 1134 | 438147 | 21 | 376 | 67 | 0 |
| grass_off | 25.38 | 0.01 | 0.03 | 100 | 31.74 | 6.23 | 1199 | 443175 | 21 | 375 | 2 | 0 |
| water_off | 25.23 | 0.02 | -0.12 | 100 | 31.51 | 6.11 | 1188 | 442135 | 19 | 376 | 13 | 0 |
| sky_off | 24.62 | 0.06 | -0.73 | 97 | 30.91 | 6.11 | 1200 | 441885 | 21 | 375 | 1 | 0 |
| blended_off | 25.14 | 0.02 | -0.21 | 99 | 31.37 | 6.08 | 1189 | 440549 | 18 | 363 | 12 | 0 |
| discard_off | 17.40 | 0.02 | -7.95 | 69 | 22.70 | 5.15 | 729 | 352217 | 16 | 335 | 472 | 0 |
| tex_tiny | 24.11 | 0.02 | -1.24 | 95 | 30.40 | 6.12 | 1201 | 443229 | 22 | 5 | 0 | 0 |
| tex_lod_bias | 24.41 | 0.05 | -0.94 | 96 | 30.67 | 6.12 | 1201 | 443229 | 22 | 377 | 0 | 0 |
| depth_store | 25.61 | 0.03 | 0.26 | 101 | 31.87 | 6.11 | 1201 | 443229 | 22 | 377 | 0 | 32640 |
| no_point_lights | 25.36 | 0.04 | 0.02 | 100 | 31.63 | 6.11 | 1201 | 443229 | 22 | 377 | 0 | 0 |
| no_point_lights_unlit | 20.27 | 0.00 | -5.07 | 80 | 26.20 | 5.77 | 1201 | 443229 | 22 | 126 | 0 | 0 |
| flat_no_blend | 16.44 | 0.02 | -8.90 | 65 | 21.89 | 5.29 | 1189 | 440549 | 18 | 0 | 12 | 0 |
| pl_framewide | 25.36 | 0.03 | 0.02 | 100 | 31.63 | 6.12 | 1201 | 443229 | 22 | 377 | 0 | 0 |
| terrain_rowmajor | 25.77 | 0.01 | 0.43 | 102 | 32.07 | 6.12 | 1201 | 443229 | 22 | 377 | 0 | 0 |
| mesh_lod_off | 28.32 | 0.04 | 2.97 | 112 | 33.20 | 4.73 | 1203 | 571216 | 22 | 377 | 0 | 0 |
| baseline_end | 25.35 | 0.01 | 0.01 | 100 | 31.55 | 6.02 | 1201 | 443229 | 22 | 377 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (4%)
- fragment shading (baseline - flat_frag): 8.73 ms (34%); vertex + raster + HSR floor 16.62 ms
- pixel-proportional work from the 1/4-area viewport: 5.87 ms (23%), rest 19.48 ms
- vertex-bound floor (flat_half_res - clear_only): 14.99 ms
- terrain: +2.93 ms (+12%) [terrain_off]
- full-detail statics: +10.97 ms (+43%) [statics_off]
- actors: +0.60 ms (+2%) [actors_off]
- object LOD: +3.95 ms (+16%) [lod_off]
- tree LOD cards: +1.40 ms (+6%) [treelod_off]
- grass: -0.03 ms (-0%) [grass_off]
- water: +0.12 ms (+0%) [water_off]
- sky + clouds: +0.73 ms (+3%) [sky_off]
- blended (effects): +0.21 ms (+1%) [blended_off]
- all alpha-tested draws: +7.95 ms (+31%) [discard_off]
- discard instruction (vs opaque): +5.32 ms (+21%) [no_discard]
- lighting/fog/grade in lit fragment programs: +5.06 ms (+20%) [unlit_frag]
- normal mapping: +2.02 ms (+8%) [no_normalmap]
- specular: +0.56 ms (+2%) [no_specular]
- terrain layers 2-5: +2.33 ms (+9%) [terrain_1layer]
- texture fetch bandwidth: +1.24 ms (+5%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.94 ms (+4%) [tex_lod_bias]
- point lights (T-P3): -0.02 ms (-0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +5.07 ms (+20%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +8.90 ms (+35%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.02 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.43 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +2.97 ms saved (+12%) [mesh_lod_off]
- run-1 timing method vs clean: 27.16 vs 25.34 ms (+1.82 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.01 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_inn

Pose [-285, -168, 118] yaw -60.0 pitch -5.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 74884/81920 KB, main 24175/32768 KB; textures 639 (no mips 0, in main 57), meshes in main 28.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 16.97 | 0.01 | 0.00 | 100 | 19.76 | 2.63 | 438 | 110654 | 26 | 216 | 0 | 0 |
| baseline_run1 | 30.61 | 0.02 | 13.64 | 180 | 33.40 | 2.63 | 438 | 110654 | 26 | 216 | 0 | 0 |
| clear_only | 1.05 | 0.00 | -15.92 | 6 | 2.67 | 1.47 | 0 | 0 | 2 | 0 | 438 | 0 |
| flat_frag | 7.47 | 0.01 | -9.50 | 44 | 9.98 | 2.36 | 438 | 110654 | 26 | 0 | 0 | 0 |
| half_res_viewport | 11.37 | 0.04 | -5.60 | 67 | 14.19 | 2.66 | 438 | 110654 | 26 | 216 | 0 | 0 |
| flat_half_res | 7.00 | 0.00 | -9.97 | 41 | 9.52 | 2.37 | 438 | 110654 | 26 | 0 | 0 | 0 |
| no_discard | 12.99 | 0.01 | -3.99 | 77 | 15.79 | 2.65 | 438 | 110654 | 26 | 216 | 0 | 0 |
| unlit_frag | 8.97 | 0.01 | -8.00 | 53 | 11.70 | 2.58 | 438 | 110654 | 26 | 125 | 0 | 0 |
| no_normalmap | 9.83 | 0.01 | -7.15 | 58 | 12.59 | 2.61 | 438 | 110654 | 25 | 125 | 0 | 0 |
| no_specular | 16.84 | 0.03 | -0.13 | 99 | 19.65 | 2.65 | 438 | 110654 | 25 | 216 | 0 | 0 |
| terrain_1layer | 16.98 | 0.00 | 0.00 | 100 | 19.83 | 2.69 | 438 | 110654 | 26 | 216 | 0 | 0 |
| terrain_off | 16.98 | 0.02 | 0.01 | 100 | 19.79 | 2.67 | 438 | 110654 | 26 | 216 | 0 | 0 |
| statics_off | 9.42 | 0.03 | -7.55 | 56 | 11.34 | 1.76 | 77 | 34344 | 18 | 60 | 361 | 0 |
| actors_off | 15.42 | 0.01 | -1.56 | 91 | 18.00 | 2.43 | 378 | 77542 | 20 | 170 | 60 | 0 |
| lod_off | 16.98 | 0.00 | 0.01 | 100 | 19.79 | 2.67 | 438 | 110654 | 26 | 216 | 0 | 0 |
| treelod_off | 16.97 | 0.03 | 0.00 | 100 | 19.82 | 2.68 | 438 | 110654 | 26 | 216 | 0 | 0 |
| grass_off | 16.98 | 0.04 | 0.01 | 100 | 19.80 | 2.67 | 438 | 110654 | 26 | 216 | 0 | 0 |
| water_off | 16.98 | 0.03 | 0.01 | 100 | 19.81 | 2.67 | 438 | 110654 | 26 | 216 | 0 | 0 |
| sky_off | 16.97 | 0.04 | -0.01 | 100 | 19.80 | 2.68 | 438 | 110654 | 26 | 216 | 0 | 0 |
| blended_off | 14.82 | 0.04 | -2.16 | 87 | 17.52 | 2.53 | 401 | 105558 | 12 | 177 | 37 | 0 |
| discard_off | 14.69 | 0.03 | -2.29 | 87 | 17.36 | 2.53 | 393 | 96815 | 21 | 199 | 45 | 0 |
| tex_tiny | 16.73 | 0.03 | -0.24 | 99 | 19.52 | 2.64 | 438 | 110654 | 26 | 2 | 0 | 0 |
| tex_lod_bias | 16.98 | 0.03 | 0.01 | 100 | 19.80 | 2.67 | 438 | 110654 | 26 | 216 | 0 | 0 |
| depth_store | 17.15 | 0.01 | 0.18 | 101 | 20.01 | 2.69 | 438 | 110654 | 26 | 216 | 0 | 32640 |
| no_point_lights | 11.72 | 0.01 | -5.25 | 69 | 14.29 | 2.41 | 438 | 110654 | 24 | 186 | 0 | 0 |
| no_point_lights_unlit | 7.19 | 0.01 | -9.78 | 42 | 9.61 | 2.28 | 438 | 110654 | 24 | 109 | 0 | 0 |
| flat_no_blend | 7.00 | 0.01 | -9.98 | 41 | 9.40 | 2.26 | 401 | 105558 | 12 | 0 | 37 | 0 |
| pl_framewide | 17.20 | 0.02 | 0.22 | 101 | 19.73 | 2.38 | 438 | 110654 | 23 | 184 | 0 | 0 |
| terrain_rowmajor | 17.02 | 0.02 | 0.05 | 100 | 19.86 | 2.68 | 438 | 110654 | 26 | 216 | 0 | 0 |
| mesh_lod_off | 18.19 | 0.06 | 1.22 | 107 | 20.47 | 2.14 | 438 | 152840 | 26 | 216 | 0 | 0 |
| baseline_end | 17.00 | 0.05 | 0.03 | 100 | 19.80 | 2.63 | 438 | 110654 | 26 | 216 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (6%)
- fragment shading (baseline - flat_frag): 9.50 ms (56%); vertex + raster + HSR floor 7.47 ms
- pixel-proportional work from the 1/4-area viewport: 7.47 ms (44%), rest 9.51 ms
- vertex-bound floor (flat_half_res - clear_only): 5.95 ms
- terrain: -0.01 ms (-0%) [terrain_off]
- full-detail statics: +7.55 ms (+44%) [statics_off]
- actors: +1.56 ms (+9%) [actors_off]
- object LOD: -0.01 ms (-0%) [lod_off]
- tree LOD cards: -0.00 ms (-0%) [treelod_off]
- grass: -0.01 ms (-0%) [grass_off]
- water: -0.01 ms (-0%) [water_off]
- sky + clouds: +0.01 ms (+0%) [sky_off]
- blended (effects): +2.16 ms (+13%) [blended_off]
- all alpha-tested draws: +2.29 ms (+13%) [discard_off]
- discard instruction (vs opaque): +3.99 ms (+23%) [no_discard]
- lighting/fog/grade in lit fragment programs: +8.00 ms (+47%) [unlit_frag]
- normal mapping: +7.15 ms (+42%) [no_normalmap]
- specular: +0.13 ms (+1%) [no_specular]
- terrain layers 2-5: -0.00 ms (-0%) [terrain_1layer]
- texture fetch bandwidth: +0.24 ms (+1%) [tex_tiny]
- fine mips (coarse LOD bias saves): -0.01 ms (-0%) [tex_lod_bias]
- point lights (T-P3): +5.25 ms (+31%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +9.78 ms (+58%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +9.98 ms (+59%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.22 ms saved (+1%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.05 ms saved (+0%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +1.22 ms saved (+7%) [mesh_lod_off]
- run-1 timing method vs clean: 30.61 vs 16.97 ms (+13.64 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.03 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## Summary

| pose | baseline ms | floor ms | fragment ms | pixel-proportional ms |
|---|---:|---:|---:|---:|
| riverwood_bridge | 41.34 | 1.05 | 9.60 | 18.04 |
| whiterun_vista | 22.15 | 1.05 | 8.52 | 5.15 |
| meadow_grass | 21.81 | 1.05 | 8.99 | 7.42 |
| riverwood_overlook | 25.34 | 1.05 | 8.73 | 5.87 |
| riverwood_inn | 16.97 | 1.05 | 9.50 | 7.47 |
