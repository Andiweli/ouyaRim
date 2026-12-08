# GPU attribution matrix

Label: **HARDWARE**; build 7c9bef2; 310 rows.

Samples per row 16, warm-up 6 frames, passes 2, run time 276.8 s.

GPU time = sampled frame, sceGxmEndScene -> fragment done, median per row, then median over passes (`clean` timing: vblank 0, display queue drained, GPU idle at scene start). Scene = sceGxmBeginScene -> done (includes vertex work overlapped with CPU submission). Spread = max - min over passes.


## riverwood_bridge

Pose [21600, -45600, -3] yaw 20.0 pitch 0.0 hour 12.0, settled at frame 163. GPU memory: CDRAM 74627/81920 KB, main 24117/32768 KB; textures 513 (no mips 0, in main 47), meshes in main 37.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 42.73 | 0.08 | 0.00 | 100 | 53.29 | 10.37 | 1859 | 683033 | 47 | 722 | 0 | 32640 |
| baseline_run1 | 42.76 | 0.02 | 0.03 | 100 | 53.36 | 10.43 | 1859 | 683033 | 47 | 722 | 0 | 32640 |
| clear_only | 1.07 | 0.00 | -41.66 | 2 | 7.20 | 5.99 | 0 | 0 | 2 | 0 | 1859 | 0 |
| flat_frag | 33.20 | 0.02 | -9.53 | 78 | 42.67 | 9.30 | 1859 | 683033 | 39 | 0 | 0 | 32640 |
| half_res_viewport | 28.40 | 0.02 | -14.33 | 66 | 39.02 | 10.50 | 1859 | 683033 | 47 | 722 | 0 | 0 |
| flat_half_res | 23.48 | 0.02 | -19.25 | 55 | 32.89 | 9.26 | 1859 | 683033 | 39 | 0 | 0 | 0 |
| no_discard | 36.59 | 0.07 | -6.14 | 86 | 47.20 | 10.40 | 1859 | 683033 | 47 | 722 | 0 | 32640 |
| unlit_frag | 37.31 | 0.13 | -5.42 | 87 | 47.41 | 9.94 | 1859 | 683033 | 47 | 261 | 0 | 32640 |
| no_normalmap | 34.64 | 0.09 | -8.09 | 81 | 45.19 | 10.37 | 1859 | 683033 | 46 | 644 | 0 | 32640 |
| no_specular | 41.23 | 0.03 | -1.50 | 96 | 51.90 | 10.49 | 1859 | 683033 | 46 | 722 | 0 | 32640 |
| terrain_1layer | 42.53 | 0.02 | -0.20 | 100 | 52.90 | 10.22 | 1859 | 683033 | 47 | 351 | 0 | 32640 |
| terrain_off | 38.28 | 0.05 | -4.45 | 90 | 48.28 | 9.82 | 1661 | 581657 | 46 | 332 | 198 | 32640 |
| statics_off | 16.75 | 0.03 | -25.98 | 39 | 24.45 | 7.52 | 402 | 306453 | 30 | 549 | 1457 | 0 |
| actors_off | 38.61 | 0.01 | -4.12 | 90 | 49.20 | 10.40 | 1814 | 654202 | 42 | 685 | 45 | 32640 |
| lod_off | 32.10 | 0.02 | -10.63 | 75 | 42.71 | 10.41 | 1828 | 532084 | 46 | 698 | 31 | 0 |
| treelod_off | 42.05 | 0.02 | -0.68 | 98 | 52.67 | 10.43 | 1830 | 678875 | 46 | 721 | 29 | 32640 |
| grass_off | 42.81 | 0.02 | 0.08 | 100 | 53.49 | 10.53 | 1859 | 683033 | 47 | 722 | 0 | 32640 |
| water_off | 42.52 | 0.03 | -0.21 | 100 | 53.19 | 10.48 | 1842 | 681195 | 46 | 719 | 17 | 32640 |
| sky_off | 42.32 | 0.06 | -0.41 | 99 | 53.01 | 10.52 | 1858 | 681689 | 46 | 720 | 1 | 32640 |
| blended_off | 40.40 | 0.00 | -2.33 | 95 | 50.74 | 10.17 | 1760 | 660969 | 19 | 593 | 99 | 32640 |
| discard_off | 22.38 | 0.01 | -20.35 | 52 | 31.69 | 9.10 | 1175 | 521250 | 41 | 672 | 684 | 0 |
| tex_tiny | 41.92 | 0.01 | -0.81 | 98 | 52.61 | 10.49 | 1859 | 683033 | 47 | 5 | 0 | 32640 |
| tex_lod_bias | 42.47 | 0.02 | -0.26 | 99 | 53.18 | 10.54 | 1859 | 683033 | 47 | 722 | 0 | 32640 |
| depth_store | 43.53 | 0.04 | 0.81 | 102 | 54.27 | 10.51 | 1859 | 683033 | 47 | 722 | 0 | 32640 |
| no_point_lights | 40.73 | 0.03 | -2.00 | 95 | 50.50 | 9.56 | 1859 | 683033 | 44 | 711 | 0 | 32640 |
| no_point_lights_unlit | 36.16 | 0.11 | -6.57 | 85 | 45.39 | 9.02 | 1859 | 683033 | 44 | 254 | 0 | 32640 |
| flat_no_blend | 31.25 | 0.07 | -11.48 | 73 | 40.51 | 9.09 | 1760 | 660969 | 19 | 0 | 99 | 32640 |
| pl_framewide | 53.50 | 0.05 | 10.77 | 125 | 63.41 | 9.77 | 1859 | 683033 | 43 | 707 | 0 | 32640 |
| terrain_rowmajor | 42.32 | 0.01 | -0.41 | 99 | 52.96 | 10.50 | 1859 | 683033 | 47 | 722 | 0 | 32640 |
| mesh_lod_off | 48.18 | 0.14 | 5.45 | 113 | 57.05 | 8.68 | 1860 | 886118 | 47 | 722 | 0 | 32640 |
| baseline_end | 42.70 | 0.06 | -0.03 | 100 | 53.31 | 10.40 | 1859 | 683033 | 47 | 722 | 0 | 32640 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.07 ms (2%)
- fragment shading (baseline - flat_frag): 9.53 ms (22%); vertex + raster + HSR floor 33.20 ms
- pixel-proportional work from the 1/4-area viewport: 19.10 ms (45%), rest 23.63 ms
- vertex-bound floor (flat_half_res - clear_only): 22.41 ms
- terrain: +4.45 ms (+10%) [terrain_off]
- full-detail statics: +25.98 ms (+61%) [statics_off]
- actors: +4.12 ms (+10%) [actors_off]
- object LOD: +10.63 ms (+25%) [lod_off]
- tree LOD cards: +0.68 ms (+2%) [treelod_off]
- grass: -0.08 ms (-0%) [grass_off]
- water: +0.21 ms (+0%) [water_off]
- sky + clouds: +0.41 ms (+1%) [sky_off]
- blended (effects): +2.33 ms (+5%) [blended_off]
- all alpha-tested draws: +20.35 ms (+48%) [discard_off]
- discard instruction (vs opaque): +6.14 ms (+14%) [no_discard]
- lighting/fog/grade in lit fragment programs: +5.42 ms (+13%) [unlit_frag]
- normal mapping: +8.09 ms (+19%) [no_normalmap]
- specular: +1.50 ms (+4%) [no_specular]
- terrain layers 2-5: +0.20 ms (+0%) [terrain_1layer]
- texture fetch bandwidth: +0.81 ms (+2%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.26 ms (+1%) [tex_lod_bias]
- point lights (T-P3): +2.00 ms (+5%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +6.57 ms (+15%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +11.48 ms (+27%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +10.77 ms saved (+25%) [pl_framewide]
- E6 terrain band index order (row-major minus band): -0.41 ms saved (-1%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +5.45 ms saved (+13%) [mesh_lod_off]
- run-1 timing method vs clean: 42.76 vs 42.73 ms (+0.03 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.03 ms
- partial-render probe: baseline 32640 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## whiterun_vista

Pose [24500, -30500, 1600] yaw -15.0 pitch -6.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 74811/81920 KB, main 24117/32768 KB; textures 513 (no mips 0, in main 47), meshes in main 37.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 22.17 | 0.05 | 0.00 | 100 | 25.87 | 3.55 | 669 | 390429 | 18 | 473 | 0 | 0 |
| baseline_run1 | 29.68 | 0.02 | 7.51 | 134 | 33.36 | 3.52 | 669 | 390429 | 18 | 473 | 0 | 0 |
| clear_only | 1.06 | 0.01 | -21.11 | 5 | 2.98 | 1.76 | 0 | 0 | 2 | 0 | 669 | 0 |
| flat_frag | 13.60 | 0.00 | -8.57 | 61 | 16.78 | 3.03 | 669 | 390429 | 18 | 0 | 0 | 0 |
| half_res_viewport | 18.11 | 0.02 | -4.06 | 82 | 21.92 | 3.60 | 669 | 390429 | 18 | 473 | 0 | 0 |
| flat_half_res | 13.46 | 0.05 | -8.71 | 61 | 16.64 | 3.02 | 669 | 390429 | 18 | 0 | 0 | 0 |
| no_discard | 17.07 | 0.01 | -5.09 | 77 | 20.77 | 3.54 | 669 | 390429 | 18 | 473 | 0 | 0 |
| unlit_frag | 18.55 | 0.03 | -3.61 | 84 | 21.98 | 3.26 | 669 | 390429 | 18 | 81 | 0 | 0 |
| no_normalmap | 21.41 | 0.04 | -0.76 | 97 | 25.12 | 3.54 | 669 | 390429 | 16 | 447 | 0 | 0 |
| no_specular | 22.11 | 0.04 | -0.05 | 100 | 25.86 | 3.58 | 669 | 390429 | 17 | 473 | 0 | 0 |
| terrain_1layer | 20.60 | 0.06 | -1.57 | 93 | 24.06 | 3.32 | 669 | 390429 | 18 | 116 | 0 | 0 |
| terrain_off | 16.85 | 0.01 | -5.32 | 76 | 19.87 | 2.85 | 459 | 282909 | 17 | 100 | 210 | 0 |
| statics_off | 14.90 | 0.03 | -7.26 | 67 | 17.90 | 2.83 | 301 | 248126 | 14 | 420 | 368 | 0 |
| actors_off | 21.60 | 0.04 | -0.57 | 97 | 25.26 | 3.50 | 646 | 375326 | 14 | 452 | 23 | 0 |
| lod_off | 19.53 | 0.07 | -2.64 | 88 | 23.24 | 3.54 | 649 | 271676 | 17 | 455 | 20 | 0 |
| treelod_off | 21.41 | 0.04 | -0.76 | 97 | 25.12 | 3.51 | 636 | 387225 | 17 | 472 | 33 | 0 |
| grass_off | 22.18 | 0.03 | 0.01 | 100 | 25.94 | 3.58 | 664 | 390039 | 17 | 471 | 5 | 0 |
| water_off | 22.12 | 0.03 | -0.05 | 100 | 25.87 | 3.58 | 664 | 389935 | 17 | 472 | 5 | 0 |
| sky_off | 20.07 | 0.06 | -2.10 | 91 | 23.82 | 3.58 | 668 | 389085 | 17 | 471 | 1 | 0 |
| blended_off | 22.01 | 0.00 | -0.15 | 99 | 25.71 | 3.55 | 658 | 387850 | 15 | 461 | 11 | 0 |
| discard_off | 15.71 | 0.02 | -6.46 | 71 | 19.04 | 3.17 | 478 | 327045 | 13 | 450 | 191 | 0 |
| tex_tiny | 21.36 | 0.01 | -0.81 | 96 | 25.02 | 3.50 | 669 | 390429 | 18 | 5 | 0 | 0 |
| tex_lod_bias | 21.90 | 0.09 | -0.27 | 99 | 25.64 | 3.60 | 669 | 390429 | 18 | 473 | 0 | 0 |
| depth_store | 22.38 | 0.03 | 0.21 | 101 | 26.12 | 3.59 | 669 | 390429 | 18 | 473 | 0 | 32640 |
| no_point_lights | 22.14 | 0.01 | -0.02 | 100 | 25.94 | 3.61 | 669 | 390429 | 18 | 473 | 0 | 0 |
| no_point_lights_unlit | 18.57 | 0.03 | -3.60 | 84 | 22.03 | 3.29 | 669 | 390429 | 18 | 81 | 0 | 0 |
| flat_no_blend | 13.48 | 0.00 | -8.69 | 61 | 16.68 | 3.03 | 658 | 387850 | 15 | 0 | 11 | 0 |
| pl_framewide | 22.16 | 0.10 | -0.00 | 100 | 26.02 | 3.66 | 669 | 390429 | 18 | 473 | 0 | 0 |
| terrain_rowmajor | 22.82 | 0.03 | 0.65 | 103 | 26.58 | 3.63 | 669 | 390429 | 18 | 473 | 0 | 0 |
| mesh_lod_off | 23.11 | 0.03 | 0.94 | 104 | 26.44 | 3.16 | 669 | 431081 | 18 | 473 | 0 | 0 |
| baseline_end | 22.19 | 0.00 | 0.02 | 100 | 25.90 | 3.55 | 669 | 390429 | 18 | 473 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.06 ms (5%)
- fragment shading (baseline - flat_frag): 8.57 ms (39%); vertex + raster + HSR floor 13.60 ms
- pixel-proportional work from the 1/4-area viewport: 5.41 ms (24%), rest 16.76 ms
- vertex-bound floor (flat_half_res - clear_only): 12.40 ms
- terrain: +5.32 ms (+24%) [terrain_off]
- full-detail statics: +7.26 ms (+33%) [statics_off]
- actors: +0.57 ms (+3%) [actors_off]
- object LOD: +2.64 ms (+12%) [lod_off]
- tree LOD cards: +0.76 ms (+3%) [treelod_off]
- grass: -0.01 ms (-0%) [grass_off]
- water: +0.05 ms (+0%) [water_off]
- sky + clouds: +2.10 ms (+9%) [sky_off]
- blended (effects): +0.15 ms (+1%) [blended_off]
- all alpha-tested draws: +6.46 ms (+29%) [discard_off]
- discard instruction (vs opaque): +5.09 ms (+23%) [no_discard]
- lighting/fog/grade in lit fragment programs: +3.61 ms (+16%) [unlit_frag]
- normal mapping: +0.76 ms (+3%) [no_normalmap]
- specular: +0.05 ms (+0%) [no_specular]
- terrain layers 2-5: +1.57 ms (+7%) [terrain_1layer]
- texture fetch bandwidth: +0.81 ms (+4%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.27 ms (+1%) [tex_lod_bias]
- point lights (T-P3): +0.02 ms (+0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +3.60 ms (+16%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +8.69 ms (+39%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): -0.00 ms saved (-0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.65 ms saved (+3%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +0.94 ms saved (+4%) [mesh_lod_off]
- run-1 timing method vs clean: 29.68 vs 22.17 ms (+7.51 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.02 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## meadow_grass

Pose [14336, -22528, -3280] yaw 0.0 pitch -8.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 75991/81920 KB, main 23268/32768 KB; textures 539 (no mips 0, in main 42), meshes in main 35.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 21.84 | 0.03 | 0.00 | 100 | 27.45 | 5.45 | 1060 | 314923 | 22 | 415 | 0 | 0 |
| baseline_run1 | 27.75 | 0.06 | 5.90 | 127 | 33.38 | 5.46 | 1060 | 314923 | 22 | 415 | 0 | 0 |
| clear_only | 1.06 | 0.01 | -20.78 | 5 | 4.10 | 2.88 | 0 | 0 | 2 | 0 | 1060 | 0 |
| flat_frag | 12.86 | 0.01 | -8.98 | 59 | 17.80 | 4.79 | 1060 | 314923 | 20 | 0 | 0 | 0 |
| half_res_viewport | 16.37 | 0.00 | -5.47 | 75 | 22.07 | 5.53 | 1060 | 314923 | 22 | 415 | 0 | 0 |
| flat_half_res | 11.96 | 0.02 | -9.88 | 55 | 16.91 | 4.79 | 1060 | 314923 | 20 | 0 | 0 | 0 |
| no_discard | 16.29 | 0.00 | -5.55 | 75 | 21.91 | 5.44 | 1060 | 314923 | 22 | 415 | 0 | 0 |
| unlit_frag | 17.30 | 0.03 | -4.54 | 79 | 22.62 | 5.16 | 1060 | 314923 | 22 | 140 | 0 | 0 |
| no_normalmap | 20.15 | 0.01 | -1.70 | 92 | 25.64 | 5.33 | 1060 | 314923 | 20 | 354 | 0 | 0 |
| no_specular | 21.30 | 0.04 | -0.54 | 98 | 26.91 | 5.44 | 1060 | 314923 | 21 | 415 | 0 | 0 |
| terrain_1layer | 19.58 | 0.03 | -2.27 | 90 | 25.15 | 5.42 | 1060 | 314923 | 22 | 210 | 0 | 0 |
| terrain_off | 18.93 | 0.04 | -2.91 | 87 | 24.18 | 5.08 | 939 | 252971 | 21 | 198 | 121 | 0 |
| statics_off | 13.83 | 0.01 | -8.02 | 63 | 17.66 | 3.67 | 212 | 188842 | 18 | 271 | 848 | 0 |
| actors_off | 21.22 | 0.00 | -0.62 | 97 | 26.80 | 5.42 | 1035 | 295590 | 18 | 393 | 25 | 0 |
| lod_off | 19.33 | 0.02 | -2.52 | 88 | 24.95 | 5.48 | 1044 | 222155 | 21 | 397 | 16 | 0 |
| treelod_off | 21.29 | 0.11 | -0.55 | 97 | 26.94 | 5.46 | 1035 | 311205 | 21 | 414 | 25 | 0 |
| grass_off | 20.42 | 0.05 | -1.43 | 93 | 26.07 | 5.49 | 1048 | 306537 | 21 | 412 | 12 | 0 |
| water_off | 21.84 | 0.10 | -0.00 | 100 | 27.49 | 5.50 | 1053 | 314299 | 19 | 414 | 7 | 0 |
| sky_off | 20.41 | 0.07 | -1.43 | 93 | 26.08 | 5.52 | 1059 | 313579 | 21 | 413 | 1 | 0 |
| blended_off | 21.74 | 0.05 | -0.11 | 100 | 27.38 | 5.47 | 1048 | 312945 | 17 | 398 | 12 | 0 |
| discard_off | 15.02 | 0.02 | -6.83 | 69 | 20.00 | 4.84 | 736 | 254525 | 17 | 369 | 324 | 0 |
| tex_tiny | 20.58 | 0.01 | -1.26 | 94 | 26.36 | 5.60 | 1060 | 314923 | 22 | 5 | 0 | 0 |
| tex_lod_bias | 21.30 | 0.02 | -0.54 | 98 | 27.09 | 5.64 | 1060 | 314923 | 22 | 415 | 0 | 0 |
| depth_store | 22.08 | 0.02 | 0.24 | 101 | 27.77 | 5.53 | 1060 | 314923 | 22 | 415 | 0 | 32640 |
| no_point_lights | 21.85 | 0.01 | 0.01 | 100 | 27.54 | 5.55 | 1060 | 314923 | 22 | 415 | 0 | 0 |
| no_point_lights_unlit | 17.31 | 0.09 | -4.53 | 79 | 22.64 | 5.19 | 1060 | 314923 | 22 | 140 | 0 | 0 |
| flat_no_blend | 12.75 | 0.04 | -9.10 | 58 | 17.65 | 4.75 | 1048 | 312945 | 17 | 0 | 12 | 0 |
| pl_framewide | 21.86 | 0.02 | 0.02 | 100 | 27.53 | 5.52 | 1060 | 314923 | 22 | 415 | 0 | 0 |
| terrain_rowmajor | 22.23 | 0.06 | 0.38 | 102 | 27.95 | 5.53 | 1060 | 314923 | 22 | 415 | 0 | 0 |
| mesh_lod_off | 24.46 | 0.00 | 2.62 | 112 | 29.03 | 4.40 | 1064 | 426209 | 22 | 416 | 0 | 0 |
| baseline_end | 21.83 | 0.03 | -0.01 | 100 | 27.46 | 5.44 | 1060 | 314923 | 22 | 415 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.06 ms (5%)
- fragment shading (baseline - flat_frag): 8.98 ms (41%); vertex + raster + HSR floor 12.86 ms
- pixel-proportional work from the 1/4-area viewport: 7.29 ms (33%), rest 14.55 ms
- vertex-bound floor (flat_half_res - clear_only): 10.90 ms
- terrain: +2.91 ms (+13%) [terrain_off]
- full-detail statics: +8.02 ms (+37%) [statics_off]
- actors: +0.62 ms (+3%) [actors_off]
- object LOD: +2.52 ms (+12%) [lod_off]
- tree LOD cards: +0.55 ms (+3%) [treelod_off]
- grass: +1.43 ms (+7%) [grass_off]
- water: +0.00 ms (+0%) [water_off]
- sky + clouds: +1.43 ms (+7%) [sky_off]
- blended (effects): +0.11 ms (+0%) [blended_off]
- all alpha-tested draws: +6.83 ms (+31%) [discard_off]
- discard instruction (vs opaque): +5.55 ms (+25%) [no_discard]
- lighting/fog/grade in lit fragment programs: +4.54 ms (+21%) [unlit_frag]
- normal mapping: +1.70 ms (+8%) [no_normalmap]
- specular: +0.54 ms (+2%) [no_specular]
- terrain layers 2-5: +2.27 ms (+10%) [terrain_1layer]
- texture fetch bandwidth: +1.26 ms (+6%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.54 ms (+2%) [tex_lod_bias]
- point lights (T-P3): -0.01 ms (-0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +4.53 ms (+21%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +9.10 ms (+42%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.02 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.38 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +2.62 ms saved (+12%) [mesh_lod_off]
- run-1 timing method vs clean: 27.75 vs 21.84 ms (+5.90 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.01 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_overlook

Pose [17500, -53500, 4600] yaw 30.0 pitch -15.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 77527/81920 KB, main 24660/32768 KB; textures 580 (no mips 0, in main 42), meshes in main 38.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 25.32 | 0.02 | 0.00 | 100 | 31.71 | 6.23 | 1201 | 443229 | 22 | 374 | 0 | 0 |
| baseline_run1 | 27.03 | 0.05 | 1.71 | 107 | 33.39 | 6.21 | 1201 | 443229 | 22 | 374 | 0 | 0 |
| clear_only | 1.06 | 0.01 | -24.26 | 4 | 4.59 | 3.37 | 0 | 0 | 2 | 0 | 1201 | 0 |
| flat_frag | 16.62 | 0.01 | -8.70 | 66 | 22.24 | 5.47 | 1201 | 443229 | 22 | 0 | 0 | 0 |
| half_res_viewport | 20.78 | 0.00 | -4.54 | 82 | 27.21 | 6.26 | 1201 | 443229 | 22 | 374 | 0 | 0 |
| flat_half_res | 16.05 | 0.01 | -9.27 | 63 | 21.72 | 5.49 | 1201 | 443229 | 22 | 0 | 0 | 0 |
| no_discard | 19.96 | 0.02 | -5.36 | 79 | 26.28 | 6.17 | 1201 | 443229 | 22 | 374 | 0 | 0 |
| unlit_frag | 20.33 | 0.01 | -4.99 | 80 | 26.47 | 5.97 | 1201 | 443229 | 22 | 128 | 0 | 0 |
| no_normalmap | 23.27 | 0.02 | -2.04 | 92 | 29.55 | 6.11 | 1201 | 443229 | 20 | 327 | 0 | 0 |
| no_specular | 24.76 | 0.02 | -0.56 | 98 | 31.11 | 6.17 | 1201 | 443229 | 21 | 374 | 0 | 0 |
| terrain_1layer | 23.00 | 0.04 | -2.32 | 91 | 29.26 | 6.13 | 1201 | 443229 | 22 | 187 | 0 | 0 |
| terrain_off | 22.49 | 0.01 | -2.83 | 89 | 28.50 | 5.87 | 1074 | 378205 | 21 | 169 | 127 | 0 |
| statics_off | 14.46 | 0.03 | -10.86 | 57 | 18.86 | 4.27 | 264 | 244075 | 18 | 261 | 937 | 0 |
| actors_off | 24.72 | 0.06 | -0.60 | 98 | 31.04 | 6.17 | 1178 | 428126 | 18 | 353 | 23 | 0 |
| lod_off | 21.38 | 0.01 | -3.94 | 84 | 27.73 | 6.17 | 1176 | 288433 | 21 | 350 | 25 | 0 |
| treelod_off | 23.87 | 0.02 | -1.45 | 94 | 30.14 | 6.11 | 1134 | 438147 | 21 | 373 | 67 | 0 |
| grass_off | 25.39 | 0.04 | 0.07 | 100 | 31.80 | 6.26 | 1199 | 443175 | 21 | 372 | 2 | 0 |
| water_off | 25.15 | 0.00 | -0.16 | 99 | 31.56 | 6.22 | 1188 | 442135 | 19 | 373 | 13 | 0 |
| sky_off | 24.59 | 0.03 | -0.72 | 97 | 31.01 | 6.26 | 1200 | 441885 | 21 | 372 | 1 | 0 |
| blended_off | 25.11 | 0.02 | -0.21 | 99 | 31.48 | 6.22 | 1189 | 440549 | 18 | 360 | 12 | 0 |
| discard_off | 17.44 | 0.01 | -7.88 | 69 | 22.84 | 5.24 | 729 | 352217 | 16 | 332 | 472 | 0 |
| tex_tiny | 24.09 | 0.02 | -1.23 | 95 | 30.52 | 6.28 | 1201 | 443229 | 22 | 5 | 0 | 0 |
| tex_lod_bias | 24.39 | 0.05 | -0.93 | 96 | 30.84 | 6.28 | 1201 | 443229 | 22 | 374 | 0 | 0 |
| depth_store | 25.56 | 0.02 | 0.25 | 101 | 31.97 | 6.26 | 1201 | 443229 | 22 | 374 | 0 | 32640 |
| no_point_lights | 25.35 | 0.03 | 0.03 | 100 | 31.78 | 6.26 | 1201 | 443229 | 22 | 374 | 0 | 0 |
| no_point_lights_unlit | 20.33 | 0.01 | -4.98 | 80 | 26.42 | 5.92 | 1201 | 443229 | 22 | 128 | 0 | 0 |
| flat_no_blend | 16.43 | 0.01 | -8.89 | 65 | 22.02 | 5.43 | 1189 | 440549 | 18 | 0 | 12 | 0 |
| pl_framewide | 25.30 | 0.03 | -0.01 | 100 | 31.73 | 6.28 | 1201 | 443229 | 22 | 374 | 0 | 0 |
| terrain_rowmajor | 25.77 | 0.02 | 0.46 | 102 | 32.23 | 6.29 | 1201 | 443229 | 22 | 374 | 0 | 0 |
| mesh_lod_off | 28.35 | 0.01 | 3.03 | 112 | 33.39 | 4.88 | 1203 | 571216 | 22 | 374 | 0 | 0 |
| baseline_end | 25.40 | 0.00 | 0.08 | 100 | 31.78 | 6.24 | 1201 | 443229 | 22 | 374 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.06 ms (4%)
- fragment shading (baseline - flat_frag): 8.70 ms (34%); vertex + raster + HSR floor 16.62 ms
- pixel-proportional work from the 1/4-area viewport: 6.05 ms (24%), rest 19.26 ms
- vertex-bound floor (flat_half_res - clear_only): 14.99 ms
- terrain: +2.83 ms (+11%) [terrain_off]
- full-detail statics: +10.86 ms (+43%) [statics_off]
- actors: +0.60 ms (+2%) [actors_off]
- object LOD: +3.94 ms (+16%) [lod_off]
- tree LOD cards: +1.45 ms (+6%) [treelod_off]
- grass: -0.07 ms (-0%) [grass_off]
- water: +0.16 ms (+1%) [water_off]
- sky + clouds: +0.72 ms (+3%) [sky_off]
- blended (effects): +0.21 ms (+1%) [blended_off]
- all alpha-tested draws: +7.88 ms (+31%) [discard_off]
- discard instruction (vs opaque): +5.36 ms (+21%) [no_discard]
- lighting/fog/grade in lit fragment programs: +4.99 ms (+20%) [unlit_frag]
- normal mapping: +2.04 ms (+8%) [no_normalmap]
- specular: +0.56 ms (+2%) [no_specular]
- terrain layers 2-5: +2.32 ms (+9%) [terrain_1layer]
- texture fetch bandwidth: +1.23 ms (+5%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.93 ms (+4%) [tex_lod_bias]
- point lights (T-P3): -0.03 ms (-0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +4.98 ms (+20%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +8.89 ms (+35%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): -0.01 ms saved (-0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.46 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +3.03 ms saved (+12%) [mesh_lod_off]
- run-1 timing method vs clean: 27.03 vs 25.32 ms (+1.71 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.08 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_inn

Pose [-285, -168, 118] yaw -60.0 pitch -5.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 76329/81920 KB, main 23002/32768 KB; textures 644 (no mips 0, in main 48), meshes in main 25.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 16.73 | 0.02 | 0.00 | 100 | 19.56 | 2.66 | 438 | 110654 | 26 | 215 | 0 | 0 |
| baseline_run1 | 30.56 | 0.09 | 13.83 | 183 | 33.36 | 2.65 | 438 | 110654 | 26 | 215 | 0 | 0 |
| clear_only | 1.06 | 0.01 | -15.67 | 6 | 2.68 | 1.47 | 0 | 0 | 2 | 0 | 438 | 0 |
| flat_frag | 7.37 | 0.01 | -9.36 | 44 | 9.91 | 2.39 | 438 | 110654 | 26 | 0 | 0 | 0 |
| half_res_viewport | 11.32 | 0.03 | -5.41 | 68 | 14.22 | 2.74 | 438 | 110654 | 26 | 215 | 0 | 0 |
| flat_half_res | 6.90 | 0.01 | -9.84 | 41 | 9.45 | 2.40 | 438 | 110654 | 26 | 0 | 0 | 0 |
| no_discard | 12.59 | 0.02 | -4.15 | 75 | 15.43 | 2.68 | 438 | 110654 | 26 | 215 | 0 | 0 |
| unlit_frag | 8.82 | 0.01 | -7.92 | 53 | 11.53 | 2.57 | 438 | 110654 | 26 | 125 | 0 | 0 |
| no_normalmap | 9.49 | 0.01 | -7.24 | 57 | 12.21 | 2.57 | 438 | 110654 | 25 | 125 | 0 | 0 |
| no_specular | 16.61 | 0.02 | -0.13 | 99 | 19.43 | 2.65 | 438 | 110654 | 25 | 215 | 0 | 0 |
| terrain_1layer | 16.74 | 0.04 | 0.01 | 100 | 19.59 | 2.69 | 438 | 110654 | 26 | 215 | 0 | 0 |
| terrain_off | 16.75 | 0.04 | 0.02 | 100 | 19.58 | 2.68 | 438 | 110654 | 26 | 215 | 0 | 0 |
| statics_off | 7.69 | 0.01 | -9.04 | 46 | 9.60 | 1.76 | 77 | 34344 | 18 | 59 | 361 | 0 |
| actors_off | 15.36 | 0.03 | -1.37 | 92 | 17.99 | 2.46 | 378 | 77542 | 20 | 170 | 60 | 0 |
| lod_off | 16.74 | 0.03 | 0.01 | 100 | 19.59 | 2.69 | 438 | 110654 | 26 | 215 | 0 | 0 |
| treelod_off | 16.75 | 0.03 | 0.01 | 100 | 19.59 | 2.69 | 438 | 110654 | 26 | 215 | 0 | 0 |
| grass_off | 16.74 | 0.01 | 0.00 | 100 | 19.58 | 2.69 | 438 | 110654 | 26 | 215 | 0 | 0 |
| water_off | 16.76 | 0.00 | 0.03 | 100 | 19.60 | 2.69 | 438 | 110654 | 26 | 215 | 0 | 0 |
| sky_off | 16.72 | 0.07 | -0.01 | 100 | 19.57 | 2.69 | 438 | 110654 | 26 | 215 | 0 | 0 |
| blended_off | 15.20 | 0.05 | -1.53 | 91 | 17.91 | 2.54 | 401 | 105558 | 12 | 177 | 37 | 0 |
| discard_off | 14.69 | 0.04 | -2.04 | 88 | 17.40 | 2.55 | 393 | 96815 | 21 | 198 | 45 | 0 |
| tex_tiny | 16.29 | 0.01 | -0.44 | 97 | 19.12 | 2.66 | 438 | 110654 | 26 | 2 | 0 | 0 |
| tex_lod_bias | 16.72 | 0.01 | -0.01 | 100 | 19.57 | 2.69 | 438 | 110654 | 26 | 215 | 0 | 0 |
| depth_store | 16.91 | 0.02 | 0.18 | 101 | 19.77 | 2.70 | 438 | 110654 | 26 | 215 | 0 | 32640 |
| no_point_lights | 11.95 | 0.01 | -4.78 | 71 | 14.54 | 2.43 | 438 | 110654 | 24 | 185 | 0 | 0 |
| no_point_lights_unlit | 7.29 | 0.00 | -9.44 | 44 | 9.71 | 2.26 | 438 | 110654 | 24 | 109 | 0 | 0 |
| flat_no_blend | 6.87 | 0.00 | -9.86 | 41 | 9.31 | 2.27 | 401 | 105558 | 12 | 0 | 37 | 0 |
| pl_framewide | 17.22 | 0.00 | 0.49 | 103 | 19.77 | 2.39 | 438 | 110654 | 23 | 183 | 0 | 0 |
| terrain_rowmajor | 16.76 | 0.02 | 0.03 | 100 | 19.61 | 2.68 | 438 | 110654 | 26 | 215 | 0 | 0 |
| mesh_lod_off | 17.82 | 0.01 | 1.08 | 106 | 20.13 | 2.16 | 438 | 152840 | 26 | 215 | 0 | 0 |
| baseline_end | 16.74 | 0.01 | 0.00 | 100 | 19.55 | 2.66 | 438 | 110654 | 26 | 215 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.06 ms (6%)
- fragment shading (baseline - flat_frag): 9.36 ms (56%); vertex + raster + HSR floor 7.37 ms
- pixel-proportional work from the 1/4-area viewport: 7.22 ms (43%), rest 9.51 ms
- vertex-bound floor (flat_half_res - clear_only): 5.83 ms
- terrain: -0.02 ms (-0%) [terrain_off]
- full-detail statics: +9.04 ms (+54%) [statics_off]
- actors: +1.37 ms (+8%) [actors_off]
- object LOD: -0.01 ms (-0%) [lod_off]
- tree LOD cards: -0.01 ms (-0%) [treelod_off]
- grass: -0.00 ms (-0%) [grass_off]
- water: -0.03 ms (-0%) [water_off]
- sky + clouds: +0.01 ms (+0%) [sky_off]
- blended (effects): +1.53 ms (+9%) [blended_off]
- all alpha-tested draws: +2.04 ms (+12%) [discard_off]
- discard instruction (vs opaque): +4.15 ms (+25%) [no_discard]
- lighting/fog/grade in lit fragment programs: +7.92 ms (+47%) [unlit_frag]
- normal mapping: +7.24 ms (+43%) [no_normalmap]
- specular: +0.13 ms (+1%) [no_specular]
- terrain layers 2-5: -0.01 ms (-0%) [terrain_1layer]
- texture fetch bandwidth: +0.44 ms (+3%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.01 ms (+0%) [tex_lod_bias]
- point lights (T-P3): +4.78 ms (+29%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +9.44 ms (+56%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +9.86 ms (+59%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.49 ms saved (+3%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.03 ms saved (+0%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +1.08 ms saved (+6%) [mesh_lod_off]
- run-1 timing method vs clean: 30.56 vs 16.73 ms (+13.83 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.00 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## Summary

| pose | baseline ms | floor ms | fragment ms | pixel-proportional ms |
|---|---:|---:|---:|---:|
| riverwood_bridge | 42.73 | 1.07 | 9.53 | 19.10 |
| whiterun_vista | 22.17 | 1.06 | 8.57 | 5.41 |
| meadow_grass | 21.84 | 1.06 | 8.98 | 7.29 |
| riverwood_overlook | 25.32 | 1.06 | 8.70 | 6.05 |
| riverwood_inn | 16.73 | 1.06 | 9.36 | 7.22 |
