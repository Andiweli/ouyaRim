# GPU attribution matrix

Label: **HARDWARE**; build bea8a8c; 320 rows.

Samples per row 16, warm-up 6 frames, passes 2, run time 277.1 s.

GPU time = sampled frame, sceGxmEndScene -> fragment done, median per row, then median over passes (`clean` timing: vblank 0, display queue drained, GPU idle at scene start). Scene = sceGxmBeginScene -> done (includes vertex work overlapped with CPU submission). Spread = max - min over passes.


## riverwood_bridge

Pose [21600, -45600, -3] yaw 20.0 pitch 0.0 hour 12.0, settled at frame 162. GPU memory: CDRAM 74253/81920 KB, main 24434/32768 KB; textures 522 (no mips 0, in main 46), meshes in main 39.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 39.14 | 0.07 | 0.00 | 100 | 49.66 | 10.30 | 1859 | 625275 | 47 | 716 | 0 | 32640 |
| baseline_run1 | 39.15 | 0.09 | 0.01 | 100 | 49.69 | 10.37 | 1859 | 625275 | 47 | 716 | 0 | 32640 |
| clear_only | 1.06 | 0.01 | -38.08 | 3 | 7.32 | 6.10 | 0 | 0 | 2 | 0 | 1859 | 0 |
| flat_frag | 29.39 | 0.07 | -9.75 | 75 | 38.92 | 9.34 | 1859 | 625275 | 39 | 0 | 0 | 32640 |
| half_res_viewport | 27.05 | 0.00 | -12.09 | 69 | 37.80 | 10.58 | 1859 | 625275 | 47 | 716 | 0 | 0 |
| flat_half_res | 22.09 | 0.01 | -17.05 | 56 | 31.57 | 9.30 | 1859 | 625275 | 39 | 0 | 0 | 0 |
| no_discard | 32.41 | 0.04 | -6.73 | 83 | 43.08 | 10.50 | 1859 | 625275 | 47 | 716 | 0 | 32640 |
| unlit_frag | 33.61 | 0.09 | -5.53 | 86 | 43.86 | 10.06 | 1859 | 625275 | 47 | 260 | 0 | 32640 |
| no_normalmap | 28.86 | 0.04 | -10.28 | 74 | 39.50 | 10.46 | 1859 | 625275 | 46 | 638 | 0 | 0 |
| no_specular | 38.42 | 0.03 | -0.72 | 98 | 49.06 | 10.49 | 1859 | 625275 | 46 | 716 | 0 | 32640 |
| terrain_1layer | 38.90 | 0.01 | -0.24 | 99 | 49.37 | 10.28 | 1859 | 625275 | 47 | 350 | 0 | 32640 |
| terrain_off | 32.15 | 0.01 | -6.99 | 82 | 42.15 | 9.84 | 1661 | 523899 | 46 | 332 | 198 | 0 |
| statics_off | 16.78 | 0.03 | -22.36 | 43 | 24.55 | 7.62 | 402 | 306453 | 30 | 543 | 1457 | 0 |
| occlusion_off | 39.18 | 0.08 | 0.04 | 100 | 49.73 | 10.41 | 1859 | 625275 | 47 | 716 | 0 | 32640 |
| actors_off | 37.97 | 0.02 | -1.17 | 97 | 48.55 | 10.38 | 1814 | 596444 | 42 | 679 | 45 | 32640 |
| lod_off | 29.57 | 0.01 | -9.58 | 76 | 40.24 | 10.48 | 1828 | 474326 | 46 | 692 | 31 | 0 |
| treelod_off | 38.66 | 0.06 | -0.48 | 99 | 49.31 | 10.48 | 1830 | 621117 | 46 | 715 | 29 | 32640 |
| grass_off | 39.18 | 0.06 | 0.04 | 100 | 49.95 | 10.59 | 1859 | 625275 | 47 | 716 | 0 | 32640 |
| water_off | 39.00 | 0.00 | -0.14 | 100 | 49.72 | 10.53 | 1842 | 623437 | 46 | 713 | 17 | 32640 |
| sky_off | 38.74 | 0.10 | -0.40 | 99 | 49.50 | 10.56 | 1858 | 623931 | 46 | 714 | 1 | 32640 |
| blended_off | 37.05 | 0.00 | -2.09 | 95 | 47.43 | 10.20 | 1760 | 603211 | 19 | 587 | 99 | 32640 |
| discard_off | 21.39 | 0.01 | -17.75 | 55 | 30.75 | 9.18 | 1175 | 481320 | 41 | 666 | 684 | 0 |
| tex_tiny | 38.24 | 0.02 | -0.90 | 98 | 48.92 | 10.49 | 1859 | 625275 | 47 | 5 | 0 | 32640 |
| tex_lod_bias | 38.88 | 0.04 | -0.26 | 99 | 49.67 | 10.59 | 1859 | 625275 | 47 | 716 | 0 | 32640 |
| depth_store | 40.11 | 0.16 | 0.97 | 102 | 50.89 | 10.59 | 1859 | 625275 | 47 | 716 | 0 | 32640 |
| no_point_lights | 37.95 | 0.04 | -1.19 | 97 | 47.76 | 9.64 | 1859 | 625275 | 44 | 705 | 0 | 32640 |
| no_point_lights_unlit | 33.20 | 0.04 | -5.95 | 85 | 42.42 | 9.07 | 1859 | 625275 | 44 | 253 | 0 | 32640 |
| flat_no_blend | 27.63 | 0.01 | -11.51 | 71 | 36.97 | 9.16 | 1760 | 603211 | 19 | 0 | 99 | 32640 |
| pl_framewide | 51.06 | 0.01 | 11.92 | 130 | 60.97 | 9.77 | 1859 | 625275 | 43 | 701 | 0 | 32640 |
| terrain_rowmajor | 39.96 | 0.05 | 0.82 | 102 | 50.71 | 10.57 | 1859 | 625275 | 47 | 716 | 0 | 32640 |
| mesh_lod_off | 47.85 | 0.06 | 8.70 | 122 | 56.75 | 8.72 | 1860 | 886118 | 47 | 716 | 0 | 32640 |
| baseline_end | 39.18 | 0.08 | 0.04 | 100 | 49.83 | 10.44 | 1859 | 625275 | 47 | 716 | 0 | 32640 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.06 ms (3%)
- fragment shading (baseline - flat_frag): 9.75 ms (25%); vertex + raster + HSR floor 29.39 ms
- pixel-proportional work from the 1/4-area viewport: 16.12 ms (41%), rest 23.03 ms
- vertex-bound floor (flat_half_res - clear_only): 21.03 ms
- terrain: +6.99 ms (+18%) [terrain_off]
- full-detail statics: +22.36 ms (+57%) [statics_off]
- actors: +1.17 ms (+3%) [actors_off]
- object LOD: +9.58 ms (+24%) [lod_off]
- tree LOD cards: +0.48 ms (+1%) [treelod_off]
- grass: -0.04 ms (-0%) [grass_off]
- water: +0.14 ms (+0%) [water_off]
- sky + clouds: +0.40 ms (+1%) [sky_off]
- blended (effects): +2.09 ms (+5%) [blended_off]
- all alpha-tested draws: +17.75 ms (+45%) [discard_off]
- discard instruction (vs opaque): +6.73 ms (+17%) [no_discard]
- lighting/fog/grade in lit fragment programs: +5.53 ms (+14%) [unlit_frag]
- normal mapping: +10.28 ms (+26%) [no_normalmap]
- specular: +0.72 ms (+2%) [no_specular]
- terrain layers 2-5: +0.24 ms (+1%) [terrain_1layer]
- texture fetch bandwidth: +0.90 ms (+2%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.26 ms (+1%) [tex_lod_bias]
- point lights (T-P3): +1.19 ms (+3%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +5.95 ms (+15%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +11.51 ms (+29%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +11.92 ms saved (+30%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.82 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +8.70 ms saved (+22%) [mesh_lod_off]
- run-1 timing method vs clean: 39.15 vs 39.14 ms (+0.01 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.04 ms
- partial-render probe: baseline 32640 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## whiterun_vista

Pose [24500, -30500, 1600] yaw -15.0 pitch -6.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 74437/81920 KB, main 24434/32768 KB; textures 522 (no mips 0, in main 46), meshes in main 39.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 22.02 | 0.08 | 0.00 | 100 | 25.78 | 3.60 | 669 | 377457 | 18 | 480 | 0 | 0 |
| baseline_run1 | 29.61 | 0.04 | 7.59 | 134 | 33.34 | 3.58 | 669 | 377457 | 18 | 480 | 0 | 0 |
| clear_only | 1.06 | 0.01 | -20.96 | 5 | 3.04 | 1.83 | 0 | 0 | 2 | 0 | 669 | 0 |
| flat_frag | 13.48 | 0.01 | -8.54 | 61 | 16.72 | 3.07 | 669 | 377457 | 18 | 0 | 0 | 0 |
| half_res_viewport | 18.07 | 0.08 | -3.95 | 82 | 21.90 | 3.68 | 669 | 377457 | 18 | 480 | 0 | 0 |
| flat_half_res | 13.23 | 0.01 | -8.79 | 60 | 16.48 | 3.08 | 669 | 377457 | 18 | 0 | 0 | 0 |
| no_discard | 16.90 | 0.01 | -5.12 | 77 | 20.73 | 3.65 | 669 | 377457 | 18 | 480 | 0 | 0 |
| unlit_frag | 18.42 | 0.03 | -3.60 | 84 | 21.87 | 3.29 | 669 | 377457 | 18 | 82 | 0 | 0 |
| no_normalmap | 21.35 | 0.04 | -0.67 | 97 | 25.13 | 3.63 | 669 | 377457 | 16 | 454 | 0 | 0 |
| no_specular | 22.01 | 0.01 | -0.01 | 100 | 25.86 | 3.69 | 669 | 377457 | 17 | 480 | 0 | 0 |
| terrain_1layer | 20.45 | 0.01 | -1.57 | 93 | 23.98 | 3.36 | 669 | 377457 | 18 | 117 | 0 | 0 |
| terrain_off | 16.64 | 0.06 | -5.38 | 76 | 19.73 | 2.91 | 459 | 269937 | 17 | 100 | 210 | 0 |
| statics_off | 14.97 | 0.01 | -7.05 | 68 | 18.06 | 2.93 | 301 | 248126 | 14 | 427 | 368 | 0 |
| occlusion_off | 22.03 | 0.03 | 0.01 | 100 | 25.78 | 3.59 | 669 | 377457 | 18 | 480 | 0 | 0 |
| actors_off | 21.38 | 0.02 | -0.64 | 97 | 25.17 | 3.60 | 646 | 362354 | 14 | 459 | 23 | 0 |
| lod_off | 19.27 | 0.00 | -2.75 | 88 | 23.06 | 3.64 | 649 | 258704 | 17 | 462 | 20 | 0 |
| treelod_off | 21.20 | 0.02 | -0.82 | 96 | 24.95 | 3.60 | 636 | 374253 | 17 | 479 | 33 | 0 |
| grass_off | 21.98 | 0.00 | -0.04 | 100 | 25.82 | 3.69 | 664 | 377067 | 17 | 478 | 5 | 0 |
| water_off | 22.04 | 0.01 | 0.02 | 100 | 25.85 | 3.66 | 664 | 376963 | 17 | 479 | 5 | 0 |
| sky_off | 19.94 | 0.08 | -2.08 | 91 | 23.79 | 3.68 | 668 | 376113 | 17 | 478 | 1 | 0 |
| blended_off | 21.88 | 0.02 | -0.14 | 99 | 25.68 | 3.64 | 658 | 374878 | 15 | 468 | 11 | 0 |
| discard_off | 15.52 | 0.02 | -6.50 | 70 | 19.00 | 3.32 | 478 | 316037 | 13 | 457 | 191 | 0 |
| tex_tiny | 21.26 | 0.00 | -0.76 | 97 | 25.06 | 3.63 | 669 | 377457 | 18 | 5 | 0 | 0 |
| tex_lod_bias | 21.72 | 0.03 | -0.30 | 99 | 25.65 | 3.75 | 669 | 377457 | 18 | 480 | 0 | 0 |
| depth_store | 22.21 | 0.04 | 0.19 | 101 | 26.07 | 3.69 | 669 | 377457 | 18 | 480 | 0 | 32640 |
| no_point_lights | 22.03 | 0.03 | 0.01 | 100 | 25.89 | 3.70 | 669 | 377457 | 18 | 480 | 0 | 0 |
| no_point_lights_unlit | 18.42 | 0.02 | -3.60 | 84 | 21.87 | 3.29 | 669 | 377457 | 18 | 82 | 0 | 0 |
| flat_no_blend | 13.31 | 0.01 | -8.71 | 60 | 16.49 | 3.04 | 658 | 374878 | 15 | 0 | 11 | 0 |
| pl_framewide | 22.02 | 0.06 | -0.00 | 100 | 25.88 | 3.70 | 669 | 377457 | 18 | 480 | 0 | 0 |
| terrain_rowmajor | 22.66 | 0.04 | 0.64 | 103 | 26.52 | 3.69 | 669 | 377457 | 18 | 480 | 0 | 0 |
| mesh_lod_off | 23.18 | 0.04 | 1.16 | 105 | 26.56 | 3.20 | 669 | 431081 | 18 | 480 | 0 | 0 |
| baseline_end | 22.02 | 0.01 | -0.00 | 100 | 25.76 | 3.60 | 669 | 377457 | 18 | 480 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.06 ms (5%)
- fragment shading (baseline - flat_frag): 8.54 ms (39%); vertex + raster + HSR floor 13.48 ms
- pixel-proportional work from the 1/4-area viewport: 5.27 ms (24%), rest 16.75 ms
- vertex-bound floor (flat_half_res - clear_only): 12.17 ms
- terrain: +5.38 ms (+24%) [terrain_off]
- full-detail statics: +7.05 ms (+32%) [statics_off]
- actors: +0.64 ms (+3%) [actors_off]
- object LOD: +2.75 ms (+12%) [lod_off]
- tree LOD cards: +0.82 ms (+4%) [treelod_off]
- grass: +0.04 ms (+0%) [grass_off]
- water: -0.02 ms (-0%) [water_off]
- sky + clouds: +2.08 ms (+9%) [sky_off]
- blended (effects): +0.14 ms (+1%) [blended_off]
- all alpha-tested draws: +6.50 ms (+30%) [discard_off]
- discard instruction (vs opaque): +5.12 ms (+23%) [no_discard]
- lighting/fog/grade in lit fragment programs: +3.60 ms (+16%) [unlit_frag]
- normal mapping: +0.67 ms (+3%) [no_normalmap]
- specular: +0.01 ms (+0%) [no_specular]
- terrain layers 2-5: +1.57 ms (+7%) [terrain_1layer]
- texture fetch bandwidth: +0.76 ms (+3%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.30 ms (+1%) [tex_lod_bias]
- point lights (T-P3): -0.01 ms (-0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +3.60 ms (+16%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +8.71 ms (+40%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): -0.00 ms saved (-0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.64 ms saved (+3%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +1.16 ms saved (+5%) [mesh_lod_off]
- run-1 timing method vs clean: 29.61 vs 22.02 ms (+7.59 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.00 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## meadow_grass

Pose [14336, -22528, -3280] yaw 0.0 pitch -8.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 75963/81920 KB, main 23502/32768 KB; textures 545 (no mips 0, in main 42), meshes in main 36.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 21.39 | 0.02 | 0.00 | 100 | 26.93 | 5.38 | 1060 | 295518 | 22 | 413 | 0 | 0 |
| baseline_run1 | 27.79 | 0.05 | 6.41 | 130 | 33.35 | 5.39 | 1060 | 295518 | 22 | 413 | 0 | 0 |
| clear_only | 1.05 | 0.01 | -20.33 | 5 | 4.12 | 2.92 | 0 | 0 | 2 | 0 | 1060 | 0 |
| flat_frag | 12.44 | 0.02 | -8.95 | 58 | 17.36 | 4.77 | 1060 | 295518 | 20 | 0 | 0 | 0 |
| half_res_viewport | 15.76 | 0.01 | -5.62 | 74 | 21.44 | 5.52 | 1060 | 295518 | 22 | 413 | 0 | 0 |
| flat_half_res | 11.57 | 0.12 | -9.82 | 54 | 16.49 | 4.77 | 1060 | 295518 | 20 | 0 | 0 | 0 |
| no_discard | 15.84 | 0.02 | -5.55 | 74 | 21.49 | 5.47 | 1060 | 295518 | 22 | 413 | 0 | 0 |
| unlit_frag | 16.93 | 0.08 | -4.45 | 79 | 22.28 | 5.15 | 1060 | 295518 | 22 | 142 | 0 | 0 |
| no_normalmap | 19.80 | 0.06 | -1.59 | 93 | 25.27 | 5.33 | 1060 | 295518 | 20 | 352 | 0 | 0 |
| no_specular | 20.88 | 0.05 | -0.50 | 98 | 26.51 | 5.47 | 1060 | 295518 | 21 | 413 | 0 | 0 |
| terrain_1layer | 19.15 | 0.00 | -2.23 | 90 | 24.75 | 5.37 | 1060 | 295518 | 22 | 212 | 0 | 0 |
| terrain_off | 18.51 | 0.02 | -2.88 | 87 | 23.79 | 5.13 | 939 | 233566 | 21 | 198 | 121 | 0 |
| statics_off | 13.81 | 0.02 | -7.58 | 65 | 17.82 | 3.83 | 212 | 188842 | 18 | 269 | 848 | 0 |
| occlusion_off | 21.39 | 0.06 | 0.00 | 100 | 26.98 | 5.43 | 1060 | 295518 | 22 | 413 | 0 | 0 |
| actors_off | 20.68 | 0.11 | -0.71 | 97 | 26.28 | 5.45 | 1035 | 276185 | 18 | 391 | 25 | 0 |
| lod_off | 18.79 | 0.01 | -2.60 | 88 | 24.42 | 5.48 | 1044 | 202750 | 21 | 395 | 16 | 0 |
| treelod_off | 20.81 | 0.02 | -0.58 | 97 | 26.42 | 5.47 | 1035 | 291800 | 21 | 412 | 25 | 0 |
| grass_off | 19.84 | 0.01 | -1.55 | 93 | 25.51 | 5.51 | 1048 | 287132 | 21 | 410 | 12 | 0 |
| water_off | 21.39 | 0.03 | 0.00 | 100 | 27.05 | 5.51 | 1053 | 294894 | 19 | 412 | 7 | 0 |
| sky_off | 20.06 | 0.10 | -1.33 | 94 | 25.74 | 5.53 | 1059 | 294174 | 21 | 411 | 1 | 0 |
| blended_off | 21.28 | 0.03 | -0.10 | 100 | 26.93 | 5.48 | 1048 | 293540 | 17 | 396 | 12 | 0 |
| discard_off | 14.66 | 0.01 | -6.72 | 69 | 19.65 | 4.81 | 736 | 242262 | 17 | 367 | 324 | 0 |
| tex_tiny | 20.22 | 0.00 | -1.17 | 95 | 25.88 | 5.49 | 1060 | 295518 | 22 | 5 | 0 | 0 |
| tex_lod_bias | 20.83 | 0.01 | -0.56 | 97 | 26.54 | 5.54 | 1060 | 295518 | 22 | 413 | 0 | 0 |
| depth_store | 21.65 | 0.04 | 0.26 | 101 | 27.37 | 5.54 | 1060 | 295518 | 22 | 413 | 0 | 32640 |
| no_point_lights | 21.41 | 0.05 | 0.02 | 100 | 27.10 | 5.54 | 1060 | 295518 | 22 | 413 | 0 | 0 |
| no_point_lights_unlit | 16.94 | 0.01 | -4.45 | 79 | 22.27 | 5.15 | 1060 | 295518 | 22 | 142 | 0 | 0 |
| flat_no_blend | 12.31 | 0.02 | -9.07 | 58 | 17.21 | 4.73 | 1048 | 293540 | 17 | 0 | 12 | 0 |
| pl_framewide | 21.43 | 0.01 | 0.04 | 100 | 27.16 | 5.55 | 1060 | 295518 | 22 | 413 | 0 | 0 |
| terrain_rowmajor | 21.79 | 0.07 | 0.40 | 102 | 27.51 | 5.54 | 1060 | 295518 | 22 | 413 | 0 | 0 |
| mesh_lod_off | 24.34 | 0.06 | 2.96 | 114 | 28.87 | 4.40 | 1064 | 426209 | 22 | 414 | 0 | 0 |
| baseline_end | 21.38 | 0.06 | -0.00 | 100 | 26.91 | 5.38 | 1060 | 295518 | 22 | 413 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (5%)
- fragment shading (baseline - flat_frag): 8.95 ms (42%); vertex + raster + HSR floor 12.44 ms
- pixel-proportional work from the 1/4-area viewport: 7.50 ms (35%), rest 13.89 ms
- vertex-bound floor (flat_half_res - clear_only): 10.51 ms
- terrain: +2.88 ms (+13%) [terrain_off]
- full-detail statics: +7.58 ms (+35%) [statics_off]
- actors: +0.71 ms (+3%) [actors_off]
- object LOD: +2.60 ms (+12%) [lod_off]
- tree LOD cards: +0.58 ms (+3%) [treelod_off]
- grass: +1.55 ms (+7%) [grass_off]
- water: -0.00 ms (-0%) [water_off]
- sky + clouds: +1.33 ms (+6%) [sky_off]
- blended (effects): +0.10 ms (+0%) [blended_off]
- all alpha-tested draws: +6.72 ms (+31%) [discard_off]
- discard instruction (vs opaque): +5.55 ms (+26%) [no_discard]
- lighting/fog/grade in lit fragment programs: +4.45 ms (+21%) [unlit_frag]
- normal mapping: +1.59 ms (+7%) [no_normalmap]
- specular: +0.50 ms (+2%) [no_specular]
- terrain layers 2-5: +2.23 ms (+10%) [terrain_1layer]
- texture fetch bandwidth: +1.17 ms (+5%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.56 ms (+3%) [tex_lod_bias]
- point lights (T-P3): -0.02 ms (-0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +4.45 ms (+21%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +9.07 ms (+42%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.04 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.40 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +2.96 ms saved (+14%) [mesh_lod_off]
- run-1 timing method vs clean: 27.79 vs 21.39 ms (+6.41 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.00 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_overlook

Pose [17500, -53500, 4600] yaw 30.0 pitch -15.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 77989/81920 KB, main 23968/32768 KB; textures 580 (no mips 0, in main 41), meshes in main 37.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 24.18 | 0.01 | 0.00 | 100 | 30.50 | 6.17 | 1201 | 402467 | 22 | 375 | 0 | 0 |
| baseline_run1 | 26.96 | 0.06 | 2.78 | 112 | 33.34 | 6.23 | 1201 | 402467 | 22 | 375 | 0 | 0 |
| clear_only | 1.05 | 0.00 | -23.13 | 4 | 4.65 | 3.45 | 0 | 0 | 2 | 0 | 1201 | 0 |
| flat_frag | 15.60 | 0.02 | -8.57 | 65 | 21.32 | 5.59 | 1201 | 402467 | 22 | 0 | 0 | 0 |
| half_res_viewport | 19.62 | 0.04 | -4.56 | 81 | 26.12 | 6.33 | 1201 | 402467 | 22 | 375 | 0 | 0 |
| flat_half_res | 15.22 | 0.01 | -8.96 | 63 | 20.91 | 5.53 | 1201 | 402467 | 22 | 0 | 0 | 0 |
| no_discard | 18.84 | 0.04 | -5.34 | 78 | 25.22 | 6.23 | 1201 | 402467 | 22 | 375 | 0 | 0 |
| unlit_frag | 19.23 | 0.01 | -4.95 | 80 | 25.31 | 5.94 | 1201 | 402467 | 22 | 127 | 0 | 0 |
| no_normalmap | 22.30 | 0.00 | -1.88 | 92 | 28.60 | 6.14 | 1201 | 402467 | 20 | 328 | 0 | 0 |
| no_specular | 23.66 | 0.04 | -0.51 | 98 | 30.02 | 6.20 | 1201 | 402467 | 21 | 375 | 0 | 0 |
| terrain_1layer | 21.79 | 0.03 | -2.38 | 90 | 28.07 | 6.13 | 1201 | 402467 | 22 | 186 | 0 | 0 |
| terrain_off | 21.28 | 0.03 | -2.90 | 88 | 27.28 | 5.87 | 1074 | 337443 | 21 | 169 | 127 | 0 |
| statics_off | 14.37 | 0.02 | -9.81 | 59 | 18.89 | 4.36 | 264 | 244075 | 18 | 262 | 937 | 0 |
| occlusion_off | 24.17 | 0.02 | -0.00 | 100 | 30.44 | 6.11 | 1201 | 402467 | 22 | 375 | 0 | 0 |
| actors_off | 23.52 | 0.00 | -0.66 | 97 | 29.92 | 6.26 | 1178 | 387364 | 18 | 354 | 23 | 0 |
| lod_off | 20.30 | 0.01 | -3.87 | 84 | 26.69 | 6.23 | 1176 | 247671 | 21 | 351 | 25 | 0 |
| treelod_off | 22.68 | 0.01 | -1.49 | 94 | 29.01 | 6.15 | 1134 | 397385 | 21 | 374 | 67 | 0 |
| grass_off | 24.18 | 0.02 | 0.01 | 100 | 30.64 | 6.31 | 1199 | 402413 | 21 | 373 | 2 | 0 |
| water_off | 24.01 | 0.01 | -0.17 | 99 | 30.43 | 6.25 | 1188 | 401373 | 19 | 374 | 13 | 0 |
| sky_off | 23.50 | 0.01 | -0.68 | 97 | 30.02 | 6.36 | 1200 | 401123 | 21 | 373 | 1 | 0 |
| blended_off | 23.97 | 0.05 | -0.21 | 99 | 30.39 | 6.27 | 1189 | 399787 | 18 | 361 | 12 | 0 |
| discard_off | 16.65 | 0.01 | -7.52 | 69 | 22.10 | 5.30 | 729 | 323886 | 16 | 333 | 472 | 0 |
| tex_tiny | 22.93 | 0.01 | -1.25 | 95 | 29.38 | 6.29 | 1201 | 402467 | 22 | 5 | 0 | 0 |
| tex_lod_bias | 23.22 | 0.01 | -0.95 | 96 | 29.68 | 6.28 | 1201 | 402467 | 22 | 375 | 0 | 0 |
| depth_store | 24.43 | 0.05 | 0.26 | 101 | 30.90 | 6.31 | 1201 | 402467 | 22 | 375 | 0 | 32640 |
| no_point_lights | 24.19 | 0.00 | 0.01 | 100 | 30.64 | 6.30 | 1201 | 402467 | 22 | 375 | 0 | 0 |
| no_point_lights_unlit | 19.24 | 0.01 | -4.93 | 80 | 25.33 | 5.93 | 1201 | 402467 | 22 | 127 | 0 | 0 |
| flat_no_blend | 15.43 | 0.01 | -8.75 | 64 | 21.10 | 5.51 | 1189 | 399787 | 18 | 0 | 12 | 0 |
| pl_framewide | 24.21 | 0.05 | 0.04 | 100 | 30.69 | 6.32 | 1201 | 402467 | 22 | 375 | 0 | 0 |
| terrain_rowmajor | 24.58 | 0.01 | 0.40 | 102 | 31.12 | 6.38 | 1201 | 402467 | 22 | 375 | 0 | 0 |
| mesh_lod_off | 28.46 | 0.04 | 4.28 | 118 | 33.55 | 4.95 | 1203 | 571216 | 22 | 375 | 0 | 0 |
| baseline_end | 24.20 | 0.07 | 0.02 | 100 | 30.51 | 6.15 | 1201 | 402467 | 22 | 375 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (4%)
- fragment shading (baseline - flat_frag): 8.57 ms (35%); vertex + raster + HSR floor 15.60 ms
- pixel-proportional work from the 1/4-area viewport: 6.07 ms (25%), rest 18.10 ms
- vertex-bound floor (flat_half_res - clear_only): 14.17 ms
- terrain: +2.90 ms (+12%) [terrain_off]
- full-detail statics: +9.81 ms (+41%) [statics_off]
- actors: +0.66 ms (+3%) [actors_off]
- object LOD: +3.87 ms (+16%) [lod_off]
- tree LOD cards: +1.49 ms (+6%) [treelod_off]
- grass: -0.01 ms (-0%) [grass_off]
- water: +0.17 ms (+1%) [water_off]
- sky + clouds: +0.68 ms (+3%) [sky_off]
- blended (effects): +0.21 ms (+1%) [blended_off]
- all alpha-tested draws: +7.52 ms (+31%) [discard_off]
- discard instruction (vs opaque): +5.34 ms (+22%) [no_discard]
- lighting/fog/grade in lit fragment programs: +4.95 ms (+20%) [unlit_frag]
- normal mapping: +1.88 ms (+8%) [no_normalmap]
- specular: +0.51 ms (+2%) [no_specular]
- terrain layers 2-5: +2.38 ms (+10%) [terrain_1layer]
- texture fetch bandwidth: +1.25 ms (+5%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.95 ms (+4%) [tex_lod_bias]
- point lights (T-P3): -0.01 ms (-0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +4.93 ms (+20%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +8.75 ms (+36%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.04 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.40 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +4.28 ms saved (+18%) [mesh_lod_off]
- run-1 timing method vs clean: 26.96 vs 24.18 ms (+2.78 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.02 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_inn

Pose [-285, -168, 118] yaw -60.0 pitch -5.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 75702/81920 KB, main 23668/32768 KB; textures 646 (no mips 0, in main 50), meshes in main 27.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 17.05 | 0.02 | 0.00 | 100 | 19.97 | 2.78 | 438 | 99352 | 26 | 215 | 0 | 0 |
| baseline_run1 | 30.55 | 0.11 | 13.51 | 179 | 33.36 | 2.65 | 438 | 99352 | 26 | 215 | 0 | 0 |
| clear_only | 1.05 | 0.01 | -16.00 | 6 | 2.66 | 1.47 | 0 | 0 | 2 | 0 | 438 | 0 |
| flat_frag | 7.24 | 0.01 | -9.80 | 42 | 9.78 | 2.40 | 438 | 99352 | 26 | 0 | 0 | 0 |
| half_res_viewport | 11.13 | 0.02 | -5.92 | 65 | 13.97 | 2.68 | 438 | 99352 | 26 | 215 | 0 | 0 |
| flat_half_res | 6.79 | 0.00 | -10.26 | 40 | 9.34 | 2.40 | 438 | 99352 | 26 | 0 | 0 | 0 |
| no_discard | 13.33 | 0.00 | -3.72 | 78 | 16.16 | 2.69 | 438 | 99352 | 26 | 215 | 0 | 0 |
| unlit_frag | 8.77 | 0.01 | -8.28 | 51 | 11.49 | 2.58 | 438 | 99352 | 26 | 125 | 0 | 0 |
| no_normalmap | 9.86 | 0.01 | -7.18 | 58 | 12.59 | 2.58 | 438 | 99352 | 25 | 125 | 0 | 0 |
| no_specular | 16.92 | 0.00 | -0.12 | 99 | 19.76 | 2.68 | 438 | 99352 | 25 | 215 | 0 | 0 |
| terrain_1layer | 17.08 | 0.03 | 0.03 | 100 | 19.93 | 2.70 | 438 | 99352 | 26 | 215 | 0 | 0 |
| terrain_off | 17.05 | 0.04 | 0.01 | 100 | 19.90 | 2.70 | 438 | 99352 | 26 | 215 | 0 | 0 |
| statics_off | 10.22 | 0.08 | -6.83 | 60 | 12.16 | 1.79 | 77 | 34344 | 18 | 59 | 361 | 0 |
| occlusion_off | 17.04 | 0.01 | -0.01 | 100 | 19.81 | 2.62 | 438 | 99352 | 26 | 215 | 0 | 0 |
| actors_off | 15.25 | 0.01 | -1.79 | 89 | 17.87 | 2.46 | 378 | 66240 | 20 | 170 | 60 | 0 |
| lod_off | 17.04 | 0.01 | -0.01 | 100 | 19.89 | 2.72 | 438 | 99352 | 26 | 215 | 0 | 0 |
| treelod_off | 17.05 | 0.03 | 0.01 | 100 | 19.90 | 2.70 | 438 | 99352 | 26 | 215 | 0 | 0 |
| grass_off | 17.04 | 0.03 | -0.00 | 100 | 19.89 | 2.69 | 438 | 99352 | 26 | 215 | 0 | 0 |
| water_off | 17.05 | 0.00 | 0.01 | 100 | 19.91 | 2.69 | 438 | 99352 | 26 | 215 | 0 | 0 |
| sky_off | 17.03 | 0.02 | -0.01 | 100 | 19.92 | 2.74 | 438 | 99352 | 26 | 215 | 0 | 0 |
| blended_off | 14.14 | 0.04 | -2.90 | 83 | 16.84 | 2.55 | 401 | 94256 | 12 | 177 | 37 | 0 |
| discard_off | 14.40 | 0.01 | -2.65 | 84 | 17.11 | 2.56 | 393 | 87380 | 21 | 198 | 45 | 0 |
| tex_tiny | 16.94 | 0.00 | -0.11 | 99 | 19.76 | 2.69 | 438 | 99352 | 26 | 2 | 0 | 0 |
| tex_lod_bias | 17.07 | 0.03 | 0.02 | 100 | 19.93 | 2.70 | 438 | 99352 | 26 | 215 | 0 | 0 |
| depth_store | 17.20 | 0.01 | 0.15 | 101 | 20.04 | 2.70 | 438 | 99352 | 26 | 215 | 0 | 32640 |
| no_point_lights | 11.71 | 0.01 | -5.33 | 69 | 14.30 | 2.42 | 438 | 99352 | 24 | 185 | 0 | 0 |
| no_point_lights_unlit | 7.16 | 0.01 | -9.89 | 42 | 9.59 | 2.28 | 438 | 99352 | 24 | 109 | 0 | 0 |
| flat_no_blend | 6.70 | 0.01 | -10.35 | 39 | 9.12 | 2.28 | 401 | 94256 | 12 | 0 | 37 | 0 |
| pl_framewide | 17.47 | 0.02 | 0.42 | 102 | 20.06 | 2.44 | 438 | 99352 | 23 | 183 | 0 | 0 |
| terrain_rowmajor | 17.06 | 0.02 | 0.01 | 100 | 19.98 | 2.75 | 438 | 99352 | 26 | 215 | 0 | 0 |
| mesh_lod_off | 18.18 | 0.00 | 1.14 | 107 | 20.58 | 2.23 | 438 | 152840 | 26 | 215 | 0 | 0 |
| baseline_end | 17.07 | 0.04 | 0.02 | 100 | 19.91 | 2.71 | 438 | 99352 | 26 | 215 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (6%)
- fragment shading (baseline - flat_frag): 9.80 ms (58%); vertex + raster + HSR floor 7.24 ms
- pixel-proportional work from the 1/4-area viewport: 7.89 ms (46%), rest 9.16 ms
- vertex-bound floor (flat_half_res - clear_only): 5.74 ms
- terrain: -0.01 ms (-0%) [terrain_off]
- full-detail statics: +6.83 ms (+40%) [statics_off]
- actors: +1.79 ms (+11%) [actors_off]
- object LOD: +0.01 ms (+0%) [lod_off]
- tree LOD cards: -0.01 ms (-0%) [treelod_off]
- grass: +0.00 ms (+0%) [grass_off]
- water: -0.01 ms (-0%) [water_off]
- sky + clouds: +0.01 ms (+0%) [sky_off]
- blended (effects): +2.90 ms (+17%) [blended_off]
- all alpha-tested draws: +2.65 ms (+16%) [discard_off]
- discard instruction (vs opaque): +3.72 ms (+22%) [no_discard]
- lighting/fog/grade in lit fragment programs: +8.28 ms (+49%) [unlit_frag]
- normal mapping: +7.18 ms (+42%) [no_normalmap]
- specular: +0.12 ms (+1%) [no_specular]
- terrain layers 2-5: -0.03 ms (-0%) [terrain_1layer]
- texture fetch bandwidth: +0.11 ms (+1%) [tex_tiny]
- fine mips (coarse LOD bias saves): -0.02 ms (-0%) [tex_lod_bias]
- point lights (T-P3): +5.33 ms (+31%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +9.89 ms (+58%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +10.35 ms (+61%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.42 ms saved (+2%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.01 ms saved (+0%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +1.14 ms saved (+7%) [mesh_lod_off]
- run-1 timing method vs clean: 30.55 vs 17.05 ms (+13.51 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.02 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## Summary

| pose | baseline ms | floor ms | fragment ms | pixel-proportional ms |
|---|---:|---:|---:|---:|
| riverwood_bridge | 39.14 | 1.06 | 9.75 | 16.12 |
| whiterun_vista | 22.02 | 1.06 | 8.54 | 5.27 |
| meadow_grass | 21.39 | 1.05 | 8.95 | 7.50 |
| riverwood_overlook | 24.18 | 1.05 | 8.57 | 6.07 |
| riverwood_inn | 17.05 | 1.05 | 9.80 | 7.89 |
