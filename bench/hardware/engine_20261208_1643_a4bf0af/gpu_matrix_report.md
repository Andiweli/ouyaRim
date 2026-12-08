# GPU attribution matrix

Label: **HARDWARE**; build a4bf0af; 310 rows.

Samples per row 16, warm-up 6 frames, passes 2, run time 283.5 s.

GPU time = sampled frame, sceGxmEndScene -> fragment done, median per row, then median over passes (`clean` timing: vblank 0, display queue drained, GPU idle at scene start). Scene = sceGxmBeginScene -> done (includes vertex work overlapped with CPU submission). Spread = max - min over passes.


## riverwood_bridge

Pose [21600, -45600, -3] yaw 20.0 pitch 0.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 76609/81920 KB, main 25385/32768 KB; textures 538 (no mips 0, in main 65), meshes in main 31.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 44.51 | 0.05 | 0.00 | 100 | 54.91 | 10.24 | 1878 | 747259 | 47 | 739 | 0 | 32640 |
| baseline_run1 | 44.42 | 0.02 | -0.09 | 100 | 54.85 | 10.27 | 1878 | 747259 | 47 | 739 | 0 | 32640 |
| clear_only | 1.05 | 0.01 | -43.46 | 2 | 7.17 | 5.97 | 0 | 0 | 2 | 0 | 1878 | 0 |
| flat_frag | 34.80 | 0.01 | -9.72 | 78 | 44.13 | 9.18 | 1878 | 747259 | 39 | 0 | 0 | 32640 |
| half_res_viewport | 34.67 | 0.01 | -9.84 | 78 | 45.26 | 10.43 | 1878 | 747259 | 47 | 739 | 0 | 32640 |
| flat_half_res | 30.43 | 0.09 | -14.08 | 68 | 39.83 | 9.20 | 1878 | 747259 | 39 | 0 | 0 | 32640 |
| no_discard | 38.32 | 0.00 | -6.20 | 86 | 48.83 | 10.33 | 1878 | 747259 | 47 | 739 | 0 | 32640 |
| unlit_frag | 38.92 | 0.04 | -5.60 | 87 | 48.88 | 9.79 | 1878 | 747259 | 47 | 265 | 0 | 32640 |
| no_normalmap | 37.27 | 0.20 | -7.24 | 84 | 47.50 | 10.00 | 1878 | 747259 | 45 | 654 | 0 | 32640 |
| no_specular | 44.94 | 0.06 | 0.42 | 101 | 55.42 | 10.28 | 1878 | 747259 | 47 | 739 | 0 | 32640 |
| terrain_1layer | 44.13 | 0.00 | -0.39 | 99 | 54.35 | 10.07 | 1878 | 747259 | 47 | 369 | 0 | 32640 |
| terrain_off | 40.70 | 0.06 | -3.82 | 91 | 50.52 | 9.69 | 1680 | 645883 | 46 | 353 | 198 | 32640 |
| statics_off | 18.94 | 0.04 | -25.57 | 43 | 26.66 | 7.50 | 421 | 370679 | 30 | 559 | 1457 | 0 |
| actors_off | 42.15 | 0.00 | -2.37 | 95 | 52.46 | 10.13 | 1833 | 718428 | 42 | 702 | 45 | 32640 |
| lod_off | 32.80 | 0.05 | -11.72 | 74 | 43.19 | 10.17 | 1833 | 532028 | 46 | 701 | 45 | 0 |
| treelod_off | 43.92 | 0.13 | -0.59 | 99 | 54.37 | 10.26 | 1849 | 743101 | 46 | 738 | 29 | 32640 |
| grass_off | 44.50 | 0.03 | -0.01 | 100 | 55.06 | 10.40 | 1878 | 747259 | 47 | 739 | 0 | 32640 |
| water_off | 44.16 | 0.04 | -0.35 | 99 | 54.63 | 10.26 | 1856 | 745477 | 46 | 736 | 22 | 32640 |
| sky_off | 43.92 | 0.04 | -0.59 | 99 | 54.48 | 10.35 | 1877 | 745915 | 46 | 737 | 1 | 32640 |
| blended_off | 42.25 | 0.00 | -2.26 | 95 | 52.43 | 9.97 | 1779 | 725195 | 19 | 610 | 99 | 32640 |
| discard_off | 24.17 | 0.00 | -20.35 | 54 | 33.35 | 9.03 | 1194 | 585476 | 41 | 690 | 684 | 0 |
| tex_tiny | 43.54 | 0.01 | -0.97 | 98 | 54.05 | 10.31 | 1878 | 747259 | 47 | 5 | 0 | 32640 |
| tex_lod_bias | 44.14 | 0.02 | -0.38 | 99 | 54.75 | 10.42 | 1878 | 747259 | 47 | 739 | 0 | 32640 |
| depth_store | 45.16 | 0.04 | 0.65 | 101 | 55.74 | 10.41 | 1878 | 747259 | 47 | 739 | 0 | 32640 |
| no_point_lights | 42.21 | 0.07 | -2.30 | 95 | 51.86 | 9.48 | 1878 | 747259 | 44 | 731 | 0 | 32640 |
| no_point_lights_unlit | 37.71 | 0.02 | -6.81 | 85 | 46.73 | 8.81 | 1878 | 747259 | 44 | 259 | 0 | 32640 |
| flat_no_blend | 32.99 | 0.00 | -11.53 | 74 | 42.10 | 8.96 | 1779 | 725195 | 19 | 0 | 99 | 32640 |
| pl_framewide | 56.66 | 0.09 | 12.15 | 127 | 66.42 | 9.61 | 1878 | 747259 | 43 | 727 | 0 | 32640 |
| terrain_rowmajor | 38.41 | 0.52 | -6.11 | 86 | 48.96 | 10.40 | 1878 | 747259 | 47 | 739 | 0 | 32640 |
| mesh_lod_off | 51.24 | 0.06 | 6.73 | 115 | 60.04 | 8.58 | 1879 | 950344 | 47 | 739 | 0 | 32640 |
| baseline_end | 44.50 | 0.08 | -0.02 | 100 | 54.89 | 10.25 | 1878 | 747259 | 47 | 739 | 0 | 32640 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (2%)
- fragment shading (baseline - flat_frag): 9.72 ms (22%); vertex + raster + HSR floor 34.80 ms
- pixel-proportional work from the 1/4-area viewport: 13.12 ms (29%), rest 31.39 ms
- vertex-bound floor (flat_half_res - clear_only): 29.38 ms
- terrain: +3.82 ms (+9%) [terrain_off]
- full-detail statics: +25.57 ms (+57%) [statics_off]
- actors: +2.37 ms (+5%) [actors_off]
- object LOD: +11.72 ms (+26%) [lod_off]
- tree LOD cards: +0.59 ms (+1%) [treelod_off]
- grass: +0.01 ms (+0%) [grass_off]
- water: +0.35 ms (+1%) [water_off]
- sky + clouds: +0.59 ms (+1%) [sky_off]
- blended (effects): +2.26 ms (+5%) [blended_off]
- all alpha-tested draws: +20.35 ms (+46%) [discard_off]
- discard instruction (vs opaque): +6.20 ms (+14%) [no_discard]
- lighting/fog/grade in lit fragment programs: +5.60 ms (+13%) [unlit_frag]
- normal mapping: +7.24 ms (+16%) [no_normalmap]
- specular: -0.42 ms (-1%) [no_specular]
- terrain layers 2-5: +0.39 ms (+1%) [terrain_1layer]
- texture fetch bandwidth: +0.97 ms (+2%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.38 ms (+1%) [tex_lod_bias]
- point lights (T-P3): +2.30 ms (+5%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +6.81 ms (+15%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +11.53 ms (+26%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +12.15 ms saved (+27%) [pl_framewide]
- E6 terrain band index order (row-major minus band): -6.11 ms saved (-14%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +6.73 ms saved (+15%) [mesh_lod_off]
- run-1 timing method vs clean: 44.42 vs 44.51 ms (-0.09 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.02 ms
- partial-render probe: baseline 32640 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## whiterun_vista

Pose [24500, -30500, 1600] yaw -15.0 pitch -6.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 76793/81920 KB, main 25385/32768 KB; textures 538 (no mips 0, in main 65), meshes in main 31.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 22.59 | 0.03 | 0.00 | 100 | 26.26 | 3.51 | 686 | 402600 | 18 | 481 | 0 | 0 |
| baseline_run1 | 29.69 | 0.00 | 7.10 | 131 | 33.32 | 3.46 | 686 | 402600 | 18 | 481 | 0 | 0 |
| clear_only | 1.05 | 0.01 | -21.54 | 5 | 2.97 | 1.76 | 0 | 0 | 2 | 0 | 686 | 0 |
| flat_frag | 14.02 | 0.01 | -8.57 | 62 | 17.16 | 2.97 | 686 | 402600 | 18 | 0 | 0 | 0 |
| half_res_viewport | 18.79 | 0.07 | -3.79 | 83 | 22.50 | 3.55 | 686 | 402600 | 18 | 481 | 0 | 0 |
| flat_half_res | 13.90 | 0.03 | -8.69 | 62 | 17.05 | 3.00 | 686 | 402600 | 18 | 0 | 0 | 0 |
| no_discard | 17.50 | 0.01 | -5.09 | 77 | 21.19 | 3.54 | 686 | 402600 | 18 | 481 | 0 | 0 |
| unlit_frag | 18.96 | 0.07 | -3.63 | 84 | 22.32 | 3.18 | 686 | 402600 | 18 | 86 | 0 | 0 |
| no_normalmap | 21.89 | 0.09 | -0.69 | 97 | 25.53 | 3.48 | 686 | 402600 | 16 | 455 | 0 | 0 |
| no_specular | 22.60 | 0.04 | 0.01 | 100 | 26.35 | 3.55 | 686 | 402600 | 17 | 481 | 0 | 0 |
| terrain_1layer | 21.06 | 0.02 | -1.53 | 93 | 24.46 | 3.26 | 686 | 402600 | 18 | 126 | 0 | 0 |
| terrain_off | 17.31 | 0.02 | -5.28 | 77 | 20.33 | 2.85 | 476 | 295080 | 17 | 110 | 210 | 0 |
| statics_off | 15.31 | 0.01 | -7.28 | 68 | 18.27 | 2.81 | 318 | 260297 | 14 | 428 | 368 | 0 |
| actors_off | 21.97 | 0.06 | -0.62 | 97 | 25.55 | 3.44 | 663 | 387497 | 14 | 460 | 23 | 0 |
| lod_off | 19.57 | 0.02 | -3.02 | 87 | 23.17 | 3.45 | 650 | 271610 | 17 | 453 | 36 | 0 |
| treelod_off | 21.86 | 0.04 | -0.72 | 97 | 25.51 | 3.48 | 653 | 399396 | 17 | 480 | 33 | 0 |
| grass_off | 22.60 | 0.15 | 0.01 | 100 | 26.31 | 3.55 | 681 | 402210 | 17 | 479 | 5 | 0 |
| water_off | 22.58 | 0.09 | -0.00 | 100 | 26.26 | 3.53 | 680 | 402172 | 17 | 480 | 6 | 0 |
| sky_off | 20.66 | 0.02 | -1.93 | 91 | 24.34 | 3.53 | 685 | 401256 | 17 | 479 | 1 | 0 |
| blended_off | 22.55 | 0.05 | -0.03 | 100 | 26.21 | 3.52 | 675 | 400021 | 15 | 469 | 11 | 0 |
| discard_off | 16.15 | 0.01 | -6.44 | 72 | 19.45 | 3.16 | 495 | 339216 | 13 | 458 | 191 | 0 |
| tex_tiny | 21.85 | 0.07 | -0.74 | 97 | 25.43 | 3.44 | 686 | 402600 | 18 | 5 | 0 | 0 |
| tex_lod_bias | 22.28 | 0.07 | -0.31 | 99 | 26.02 | 3.57 | 686 | 402600 | 18 | 481 | 0 | 0 |
| depth_store | 22.83 | 0.01 | 0.24 | 101 | 26.53 | 3.54 | 686 | 402600 | 18 | 481 | 0 | 32640 |
| no_point_lights | 22.61 | 0.04 | 0.03 | 100 | 26.31 | 3.54 | 686 | 402600 | 18 | 481 | 0 | 0 |
| no_point_lights_unlit | 18.97 | 0.04 | -3.62 | 84 | 22.32 | 3.20 | 686 | 402600 | 18 | 86 | 0 | 0 |
| flat_no_blend | 13.95 | 0.04 | -8.64 | 62 | 17.06 | 2.96 | 675 | 400021 | 15 | 0 | 11 | 0 |
| pl_framewide | 22.61 | 0.02 | 0.02 | 100 | 26.32 | 3.56 | 686 | 402600 | 18 | 481 | 0 | 0 |
| terrain_rowmajor | 23.28 | 0.04 | 0.69 | 103 | 26.98 | 3.55 | 686 | 402600 | 18 | 481 | 0 | 0 |
| mesh_lod_off | 23.49 | 0.00 | 0.90 | 104 | 26.77 | 3.12 | 686 | 443252 | 18 | 481 | 0 | 0 |
| baseline_end | 22.58 | 0.04 | -0.00 | 100 | 26.30 | 3.55 | 686 | 402600 | 18 | 481 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (5%)
- fragment shading (baseline - flat_frag): 8.57 ms (38%); vertex + raster + HSR floor 14.02 ms
- pixel-proportional work from the 1/4-area viewport: 5.06 ms (22%), rest 17.53 ms
- vertex-bound floor (flat_half_res - clear_only): 12.84 ms
- terrain: +5.28 ms (+23%) [terrain_off]
- full-detail statics: +7.28 ms (+32%) [statics_off]
- actors: +0.62 ms (+3%) [actors_off]
- object LOD: +3.02 ms (+13%) [lod_off]
- tree LOD cards: +0.72 ms (+3%) [treelod_off]
- grass: -0.01 ms (-0%) [grass_off]
- water: +0.00 ms (+0%) [water_off]
- sky + clouds: +1.93 ms (+9%) [sky_off]
- blended (effects): +0.03 ms (+0%) [blended_off]
- all alpha-tested draws: +6.44 ms (+28%) [discard_off]
- discard instruction (vs opaque): +5.09 ms (+23%) [no_discard]
- lighting/fog/grade in lit fragment programs: +3.63 ms (+16%) [unlit_frag]
- normal mapping: +0.69 ms (+3%) [no_normalmap]
- specular: -0.01 ms (-0%) [no_specular]
- terrain layers 2-5: +1.53 ms (+7%) [terrain_1layer]
- texture fetch bandwidth: +0.74 ms (+3%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.31 ms (+1%) [tex_lod_bias]
- point lights (T-P3): -0.03 ms (-0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +3.62 ms (+16%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +8.64 ms (+38%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.02 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.69 ms saved (+3%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +0.90 ms saved (+4%) [mesh_lod_off]
- run-1 timing method vs clean: 29.69 vs 22.59 ms (+7.10 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.00 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## meadow_grass

Pose [14336, -22528, -3280] yaw 0.0 pitch -8.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 77766/81920 KB, main 24677/32768 KB; textures 567 (no mips 0, in main 60), meshes in main 30.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 22.52 | 0.02 | 0.00 | 100 | 28.11 | 5.47 | 1080 | 342553 | 21 | 434 | 0 | 0 |
| baseline_run1 | 27.67 | 0.05 | 5.16 | 123 | 33.32 | 5.47 | 1080 | 342553 | 21 | 434 | 0 | 0 |
| clear_only | 1.05 | 0.00 | -21.47 | 5 | 4.14 | 2.96 | 0 | 0 | 2 | 0 | 1080 | 0 |
| flat_frag | 13.38 | 0.03 | -9.14 | 59 | 18.33 | 4.81 | 1080 | 342553 | 19 | 0 | 0 | 0 |
| half_res_viewport | 16.87 | 0.01 | -5.65 | 75 | 22.56 | 5.54 | 1080 | 342553 | 21 | 434 | 0 | 0 |
| flat_half_res | 12.47 | 0.02 | -10.05 | 55 | 17.41 | 4.81 | 1080 | 342553 | 19 | 0 | 0 | 0 |
| no_discard | 16.92 | 0.02 | -5.60 | 75 | 22.60 | 5.48 | 1080 | 342553 | 21 | 434 | 0 | 0 |
| unlit_frag | 17.95 | 0.00 | -4.57 | 80 | 23.24 | 5.13 | 1080 | 342553 | 21 | 149 | 0 | 0 |
| no_normalmap | 20.91 | 0.04 | -1.61 | 93 | 26.38 | 5.31 | 1080 | 342553 | 19 | 370 | 0 | 0 |
| no_specular | 22.01 | 0.01 | -0.51 | 98 | 27.63 | 5.47 | 1080 | 342553 | 20 | 434 | 0 | 0 |
| terrain_1layer | 20.36 | 0.03 | -2.15 | 90 | 25.89 | 5.37 | 1080 | 342553 | 21 | 228 | 0 | 0 |
| terrain_off | 19.65 | 0.02 | -2.87 | 87 | 25.00 | 5.15 | 959 | 280601 | 20 | 213 | 121 | 0 |
| statics_off | 14.51 | 0.01 | -8.01 | 64 | 18.40 | 3.75 | 232 | 216472 | 17 | 287 | 848 | 0 |
| actors_off | 22.00 | 0.03 | -0.51 | 98 | 27.58 | 5.45 | 1055 | 323220 | 17 | 412 | 25 | 0 |
| lod_off | 19.38 | 0.00 | -3.14 | 86 | 24.99 | 5.44 | 1046 | 222097 | 20 | 404 | 34 | 0 |
| treelod_off | 21.91 | 0.04 | -0.61 | 97 | 27.56 | 5.49 | 1055 | 338835 | 20 | 433 | 25 | 0 |
| grass_off | 20.98 | 0.01 | -1.54 | 93 | 26.67 | 5.51 | 1068 | 334167 | 20 | 431 | 12 | 0 |
| water_off | 22.44 | 0.08 | -0.07 | 100 | 28.10 | 5.50 | 1071 | 341987 | 19 | 433 | 9 | 0 |
| sky_off | 21.20 | 0.01 | -1.32 | 94 | 26.94 | 5.54 | 1079 | 341209 | 20 | 432 | 1 | 0 |
| blended_off | 22.46 | 0.02 | -0.06 | 100 | 28.12 | 5.52 | 1068 | 340575 | 16 | 417 | 12 | 0 |
| discard_off | 15.49 | 0.01 | -7.02 | 69 | 20.55 | 4.92 | 756 | 282155 | 16 | 388 | 324 | 0 |
| tex_tiny | 21.34 | 0.01 | -1.18 | 95 | 27.03 | 5.53 | 1080 | 342553 | 21 | 5 | 0 | 0 |
| tex_lod_bias | 21.92 | 0.00 | -0.60 | 97 | 27.71 | 5.62 | 1080 | 342553 | 21 | 434 | 0 | 0 |
| depth_store | 22.81 | 0.06 | 0.29 | 101 | 28.47 | 5.53 | 1080 | 342553 | 21 | 434 | 0 | 32640 |
| no_point_lights | 22.55 | 0.05 | 0.03 | 100 | 28.27 | 5.55 | 1080 | 342553 | 21 | 434 | 0 | 0 |
| no_point_lights_unlit | 17.93 | 0.06 | -4.59 | 80 | 23.23 | 5.14 | 1080 | 342553 | 21 | 149 | 0 | 0 |
| flat_no_blend | 13.28 | 0.00 | -9.24 | 59 | 18.20 | 4.78 | 1068 | 340575 | 16 | 0 | 12 | 0 |
| pl_framewide | 22.57 | 0.05 | 0.06 | 100 | 28.25 | 5.52 | 1080 | 342553 | 21 | 434 | 0 | 0 |
| terrain_rowmajor | 22.91 | 0.02 | 0.40 | 102 | 28.65 | 5.56 | 1080 | 342553 | 21 | 434 | 0 | 0 |
| mesh_lod_off | 24.86 | 0.02 | 2.34 | 110 | 29.42 | 4.37 | 1084 | 453839 | 21 | 435 | 0 | 0 |
| baseline_end | 22.54 | 0.01 | 0.02 | 100 | 28.18 | 5.46 | 1080 | 342553 | 21 | 434 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (5%)
- fragment shading (baseline - flat_frag): 9.14 ms (41%); vertex + raster + HSR floor 13.38 ms
- pixel-proportional work from the 1/4-area viewport: 7.53 ms (33%), rest 14.99 ms
- vertex-bound floor (flat_half_res - clear_only): 11.42 ms
- terrain: +2.87 ms (+13%) [terrain_off]
- full-detail statics: +8.01 ms (+36%) [statics_off]
- actors: +0.51 ms (+2%) [actors_off]
- object LOD: +3.14 ms (+14%) [lod_off]
- tree LOD cards: +0.61 ms (+3%) [treelod_off]
- grass: +1.54 ms (+7%) [grass_off]
- water: +0.07 ms (+0%) [water_off]
- sky + clouds: +1.32 ms (+6%) [sky_off]
- blended (effects): +0.06 ms (+0%) [blended_off]
- all alpha-tested draws: +7.02 ms (+31%) [discard_off]
- discard instruction (vs opaque): +5.60 ms (+25%) [no_discard]
- lighting/fog/grade in lit fragment programs: +4.57 ms (+20%) [unlit_frag]
- normal mapping: +1.61 ms (+7%) [no_normalmap]
- specular: +0.51 ms (+2%) [no_specular]
- terrain layers 2-5: +2.15 ms (+10%) [terrain_1layer]
- texture fetch bandwidth: +1.18 ms (+5%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.60 ms (+3%) [tex_lod_bias]
- point lights (T-P3): -0.03 ms (-0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +4.59 ms (+20%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +9.24 ms (+41%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.06 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.40 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +2.34 ms saved (+10%) [mesh_lod_off]
- run-1 timing method vs clean: 27.67 vs 22.52 ms (+5.16 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.02 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_overlook

Pose [17500, -53500, 4600] yaw 30.0 pitch -15.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 79004/81920 KB, main 25736/32768 KB; textures 608 (no mips 0, in main 60), meshes in main 33.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 27.81 | 0.00 | 0.00 | 100 | 34.15 | 6.18 | 1235 | 519882 | 22 | 396 | 0 | 0 |
| baseline_run1 | 27.84 | 0.01 | 0.03 | 100 | 34.25 | 6.24 | 1235 | 519882 | 22 | 396 | 0 | 0 |
| clear_only | 1.05 | 0.00 | -26.77 | 4 | 4.63 | 3.43 | 0 | 0 | 2 | 0 | 1235 | 0 |
| flat_frag | 18.85 | 0.01 | -8.97 | 68 | 24.53 | 5.54 | 1235 | 519882 | 22 | 0 | 0 | 0 |
| half_res_viewport | 22.71 | 0.04 | -5.11 | 82 | 29.11 | 6.23 | 1235 | 519882 | 22 | 396 | 0 | 0 |
| flat_half_res | 17.98 | 0.03 | -9.83 | 65 | 23.68 | 5.55 | 1235 | 519882 | 22 | 0 | 0 | 0 |
| no_discard | 22.14 | 0.02 | -5.67 | 80 | 28.52 | 6.22 | 1235 | 519882 | 22 | 396 | 0 | 0 |
| unlit_frag | 22.73 | 0.02 | -5.08 | 82 | 28.84 | 5.91 | 1235 | 519882 | 22 | 135 | 0 | 0 |
| no_normalmap | 25.70 | 0.01 | -2.12 | 92 | 32.01 | 6.16 | 1235 | 519882 | 20 | 346 | 0 | 0 |
| no_specular | 27.20 | 0.01 | -0.62 | 98 | 33.57 | 6.24 | 1235 | 519882 | 21 | 396 | 0 | 0 |
| terrain_1layer | 25.49 | 0.02 | -2.33 | 92 | 31.77 | 6.11 | 1235 | 519882 | 22 | 208 | 0 | 0 |
| terrain_off | 24.87 | 0.02 | -2.94 | 89 | 30.90 | 5.90 | 1108 | 454858 | 21 | 194 | 127 | 0 |
| statics_off | 16.51 | 0.00 | -11.30 | 59 | 21.09 | 4.42 | 298 | 320728 | 18 | 280 | 937 | 0 |
| actors_off | 27.23 | 0.01 | -0.59 | 98 | 33.61 | 6.23 | 1212 | 504779 | 18 | 375 | 23 | 0 |
| lod_off | 21.82 | 0.06 | -5.99 | 78 | 28.11 | 6.12 | 1182 | 288403 | 21 | 350 | 53 | 0 |
| treelod_off | 26.08 | 0.03 | -1.73 | 94 | 32.38 | 6.15 | 1168 | 514800 | 21 | 395 | 67 | 0 |
| grass_off | 27.79 | 0.02 | -0.02 | 100 | 34.22 | 6.29 | 1233 | 519828 | 21 | 394 | 2 | 0 |
| water_off | 27.70 | 0.01 | -0.11 | 100 | 34.09 | 6.23 | 1216 | 518818 | 19 | 395 | 19 | 0 |
| sky_off | 27.14 | 0.04 | -0.68 | 98 | 33.59 | 6.30 | 1234 | 518538 | 21 | 394 | 1 | 0 |
| blended_off | 27.59 | 0.03 | -0.23 | 99 | 33.98 | 6.22 | 1223 | 517202 | 18 | 382 | 12 | 0 |
| discard_off | 19.47 | 0.04 | -8.34 | 70 | 24.98 | 5.34 | 763 | 428870 | 16 | 354 | 472 | 0 |
| tex_tiny | 26.57 | 0.01 | -1.24 | 96 | 33.06 | 6.32 | 1235 | 519882 | 22 | 5 | 0 | 0 |
| tex_lod_bias | 26.84 | 0.01 | -0.97 | 96 | 33.31 | 6.33 | 1235 | 519882 | 22 | 396 | 0 | 0 |
| depth_store | 28.06 | 0.01 | 0.24 | 101 | 34.53 | 6.32 | 1235 | 519882 | 22 | 396 | 0 | 32640 |
| no_point_lights | 27.81 | 0.01 | -0.00 | 100 | 34.24 | 6.29 | 1235 | 519882 | 22 | 396 | 0 | 0 |
| no_point_lights_unlit | 22.74 | 0.03 | -5.07 | 82 | 28.79 | 5.91 | 1235 | 519882 | 22 | 135 | 0 | 0 |
| flat_no_blend | 18.68 | 0.02 | -9.14 | 67 | 24.34 | 5.51 | 1223 | 517202 | 18 | 0 | 12 | 0 |
| pl_framewide | 27.82 | 0.03 | 0.01 | 100 | 34.27 | 6.30 | 1235 | 519882 | 22 | 396 | 0 | 0 |
| terrain_rowmajor | 28.25 | 0.02 | 0.44 | 102 | 34.70 | 6.28 | 1235 | 519882 | 22 | 396 | 0 | 0 |
| mesh_lod_off | 30.57 | 0.00 | 2.76 | 110 | 35.60 | 4.87 | 1237 | 647869 | 22 | 396 | 0 | 0 |
| baseline_end | 27.82 | 0.03 | 0.01 | 100 | 34.15 | 6.17 | 1235 | 519882 | 22 | 396 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (4%)
- fragment shading (baseline - flat_frag): 8.97 ms (32%); vertex + raster + HSR floor 18.85 ms
- pixel-proportional work from the 1/4-area viewport: 6.81 ms (24%), rest 21.01 ms
- vertex-bound floor (flat_half_res - clear_only): 16.93 ms
- terrain: +2.94 ms (+11%) [terrain_off]
- full-detail statics: +11.30 ms (+41%) [statics_off]
- actors: +0.59 ms (+2%) [actors_off]
- object LOD: +5.99 ms (+22%) [lod_off]
- tree LOD cards: +1.73 ms (+6%) [treelod_off]
- grass: +0.02 ms (+0%) [grass_off]
- water: +0.11 ms (+0%) [water_off]
- sky + clouds: +0.68 ms (+2%) [sky_off]
- blended (effects): +0.23 ms (+1%) [blended_off]
- all alpha-tested draws: +8.34 ms (+30%) [discard_off]
- discard instruction (vs opaque): +5.67 ms (+20%) [no_discard]
- lighting/fog/grade in lit fragment programs: +5.08 ms (+18%) [unlit_frag]
- normal mapping: +2.12 ms (+8%) [no_normalmap]
- specular: +0.62 ms (+2%) [no_specular]
- terrain layers 2-5: +2.33 ms (+8%) [terrain_1layer]
- texture fetch bandwidth: +1.24 ms (+4%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.97 ms (+4%) [tex_lod_bias]
- point lights (T-P3): +0.00 ms (+0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +5.07 ms (+18%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +9.14 ms (+33%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.01 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.44 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +2.76 ms saved (+10%) [mesh_lod_off]
- run-1 timing method vs clean: 27.84 vs 27.81 ms (+0.03 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.01 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_inn

Pose [-285, -168, 118] yaw -60.0 pitch -5.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 78085/81920 KB, main 25780/32768 KB; textures 697 (no mips 0, in main 70), meshes in main 28.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 17.42 | 0.02 | 0.00 | 100 | 20.24 | 2.67 | 438 | 110654 | 26 | 217 | 0 | 0 |
| baseline_run1 | 30.54 | 0.03 | 13.12 | 175 | 33.37 | 2.66 | 438 | 110654 | 26 | 217 | 0 | 0 |
| clear_only | 1.05 | 0.01 | -16.38 | 6 | 2.66 | 1.46 | 0 | 0 | 2 | 0 | 438 | 0 |
| flat_frag | 7.50 | 0.00 | -9.92 | 43 | 10.05 | 2.39 | 438 | 110654 | 26 | 0 | 0 | 0 |
| half_res_viewport | 11.34 | 0.12 | -6.08 | 65 | 14.17 | 2.67 | 438 | 110654 | 26 | 217 | 0 | 0 |
| flat_half_res | 7.05 | 0.01 | -10.38 | 40 | 9.59 | 2.40 | 438 | 110654 | 26 | 0 | 0 | 0 |
| no_discard | 13.70 | 0.02 | -3.72 | 79 | 16.56 | 2.69 | 438 | 110654 | 26 | 217 | 0 | 0 |
| unlit_frag | 9.02 | 0.02 | -8.40 | 52 | 11.73 | 2.56 | 438 | 110654 | 26 | 125 | 0 | 0 |
| no_normalmap | 10.05 | 0.00 | -7.37 | 58 | 12.76 | 2.56 | 438 | 110654 | 25 | 125 | 0 | 0 |
| no_specular | 17.30 | 0.03 | -0.12 | 99 | 20.12 | 2.68 | 438 | 110654 | 26 | 217 | 0 | 0 |
| terrain_1layer | 17.42 | 0.01 | -0.01 | 100 | 20.30 | 2.69 | 438 | 110654 | 26 | 217 | 0 | 0 |
| terrain_off | 17.41 | 0.03 | -0.01 | 100 | 20.26 | 2.71 | 438 | 110654 | 26 | 217 | 0 | 0 |
| statics_off | 10.62 | 0.01 | -6.80 | 61 | 12.59 | 1.80 | 77 | 34344 | 18 | 60 | 361 | 0 |
| actors_off | 15.49 | 0.01 | -1.93 | 89 | 18.13 | 2.47 | 378 | 77542 | 20 | 171 | 60 | 0 |
| lod_off | 17.42 | 0.02 | -0.01 | 100 | 20.28 | 2.70 | 438 | 110654 | 26 | 217 | 0 | 0 |
| treelod_off | 17.42 | 0.00 | 0.00 | 100 | 20.27 | 2.70 | 438 | 110654 | 26 | 217 | 0 | 0 |
| grass_off | 17.42 | 0.03 | -0.00 | 100 | 20.26 | 2.69 | 438 | 110654 | 26 | 217 | 0 | 0 |
| water_off | 17.45 | 0.01 | 0.02 | 100 | 20.30 | 2.71 | 438 | 110654 | 26 | 217 | 0 | 0 |
| sky_off | 17.41 | 0.03 | -0.01 | 100 | 20.25 | 2.68 | 438 | 110654 | 26 | 217 | 0 | 0 |
| blended_off | 14.39 | 0.05 | -3.04 | 83 | 17.07 | 2.55 | 401 | 105558 | 12 | 178 | 37 | 0 |
| discard_off | 14.77 | 0.00 | -2.65 | 85 | 17.48 | 2.55 | 393 | 96815 | 21 | 200 | 45 | 0 |
| tex_tiny | 17.36 | 0.01 | -0.06 | 100 | 20.16 | 2.65 | 438 | 110654 | 26 | 2 | 0 | 0 |
| tex_lod_bias | 17.45 | 0.00 | 0.02 | 100 | 20.29 | 2.70 | 438 | 110654 | 26 | 217 | 0 | 0 |
| depth_store | 17.59 | 0.01 | 0.17 | 101 | 20.45 | 2.70 | 438 | 110654 | 26 | 217 | 0 | 32640 |
| no_point_lights | 11.91 | 0.02 | -5.52 | 68 | 14.46 | 2.40 | 438 | 110654 | 24 | 191 | 0 | 0 |
| no_point_lights_unlit | 7.31 | 0.01 | -10.12 | 42 | 9.69 | 2.23 | 438 | 110654 | 24 | 109 | 0 | 0 |
| flat_no_blend | 7.04 | 0.00 | -10.38 | 40 | 9.48 | 2.27 | 401 | 105558 | 12 | 0 | 37 | 0 |
| pl_framewide | 17.68 | 0.03 | 0.26 | 101 | 20.26 | 2.42 | 438 | 110654 | 23 | 189 | 0 | 0 |
| terrain_rowmajor | 18.70 | 0.07 | 1.28 | 107 | 21.55 | 2.71 | 438 | 110654 | 26 | 217 | 0 | 0 |
| mesh_lod_off | 18.60 | 0.03 | 1.18 | 107 | 20.89 | 2.15 | 438 | 152840 | 26 | 217 | 0 | 0 |
| baseline_end | 17.41 | 0.03 | -0.01 | 100 | 20.22 | 2.65 | 438 | 110654 | 26 | 217 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (6%)
- fragment shading (baseline - flat_frag): 9.92 ms (57%); vertex + raster + HSR floor 7.50 ms
- pixel-proportional work from the 1/4-area viewport: 8.11 ms (47%), rest 9.32 ms
- vertex-bound floor (flat_half_res - clear_only): 6.00 ms
- terrain: +0.01 ms (+0%) [terrain_off]
- full-detail statics: +6.80 ms (+39%) [statics_off]
- actors: +1.93 ms (+11%) [actors_off]
- object LOD: +0.01 ms (+0%) [lod_off]
- tree LOD cards: +0.00 ms (+0%) [treelod_off]
- grass: +0.00 ms (+0%) [grass_off]
- water: -0.02 ms (-0%) [water_off]
- sky + clouds: +0.01 ms (+0%) [sky_off]
- blended (effects): +3.04 ms (+17%) [blended_off]
- all alpha-tested draws: +2.65 ms (+15%) [discard_off]
- discard instruction (vs opaque): +3.72 ms (+21%) [no_discard]
- lighting/fog/grade in lit fragment programs: +8.40 ms (+48%) [unlit_frag]
- normal mapping: +7.37 ms (+42%) [no_normalmap]
- specular: +0.12 ms (+1%) [no_specular]
- terrain layers 2-5: +0.01 ms (+0%) [terrain_1layer]
- texture fetch bandwidth: +0.06 ms (+0%) [tex_tiny]
- fine mips (coarse LOD bias saves): -0.02 ms (-0%) [tex_lod_bias]
- point lights (T-P3): +5.52 ms (+32%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +10.12 ms (+58%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +10.38 ms (+60%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.26 ms saved (+1%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +1.28 ms saved (+7%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +1.18 ms saved (+7%) [mesh_lod_off]
- run-1 timing method vs clean: 30.54 vs 17.42 ms (+13.12 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.01 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## Summary

| pose | baseline ms | floor ms | fragment ms | pixel-proportional ms |
|---|---:|---:|---:|---:|
| riverwood_bridge | 44.51 | 1.05 | 9.72 | 13.12 |
| whiterun_vista | 22.59 | 1.05 | 8.57 | 5.06 |
| meadow_grass | 22.52 | 1.05 | 9.14 | 7.53 |
| riverwood_overlook | 27.81 | 1.05 | 8.97 | 6.81 |
| riverwood_inn | 17.42 | 1.05 | 9.92 | 8.11 |
