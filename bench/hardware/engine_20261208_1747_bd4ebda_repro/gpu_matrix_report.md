# GPU attribution matrix

Label: **HARDWARE**; build bd4ebda; 310 rows.

Samples per row 16, warm-up 6 frames, passes 2, run time 283.3 s.

GPU time = sampled frame, sceGxmEndScene -> fragment done, median per row, then median over passes (`clean` timing: vblank 0, display queue drained, GPU idle at scene start). Scene = sceGxmBeginScene -> done (includes vertex work overlapped with CPU submission). Spread = max - min over passes.


## riverwood_bridge

Pose [21600, -45600, -3] yaw 20.0 pitch 0.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 76666/81920 KB, main 25371/32768 KB; textures 539 (no mips 0, in main 61), meshes in main 30.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 44.08 | 0.01 | 0.00 | 100 | 54.55 | 10.33 | 1878 | 747259 | 47 | 731 | 0 | 32640 |
| baseline_run1 | 44.12 | 0.20 | 0.05 | 100 | 54.58 | 10.32 | 1878 | 747259 | 47 | 731 | 0 | 32640 |
| clear_only | 1.05 | 0.00 | -43.03 | 2 | 7.26 | 6.07 | 0 | 0 | 2 | 0 | 1878 | 0 |
| flat_frag | 34.60 | 0.08 | -9.48 | 78 | 43.89 | 9.11 | 1878 | 747259 | 39 | 0 | 0 | 32640 |
| half_res_viewport | 34.02 | 0.06 | -10.06 | 77 | 44.60 | 10.40 | 1878 | 747259 | 47 | 731 | 0 | 32640 |
| flat_half_res | 29.58 | 0.01 | -14.50 | 67 | 38.85 | 9.13 | 1878 | 747259 | 39 | 0 | 0 | 32640 |
| no_discard | 37.90 | 0.01 | -6.18 | 86 | 48.38 | 10.29 | 1878 | 747259 | 47 | 731 | 0 | 32640 |
| unlit_frag | 38.57 | 0.12 | -5.51 | 88 | 48.60 | 9.83 | 1878 | 747259 | 47 | 266 | 0 | 32640 |
| no_normalmap | 37.12 | 0.04 | -6.96 | 84 | 47.39 | 10.09 | 1878 | 747259 | 46 | 653 | 0 | 32640 |
| no_specular | 42.72 | 0.03 | -1.36 | 97 | 53.14 | 10.27 | 1878 | 747259 | 46 | 731 | 0 | 32640 |
| terrain_1layer | 43.73 | 0.08 | -0.35 | 99 | 54.03 | 10.11 | 1878 | 747259 | 47 | 363 | 0 | 32640 |
| terrain_off | 41.02 | 0.01 | -3.06 | 93 | 50.88 | 9.69 | 1680 | 645883 | 46 | 346 | 198 | 32640 |
| statics_off | 18.49 | 0.00 | -25.59 | 42 | 26.19 | 7.53 | 421 | 370679 | 30 | 558 | 1457 | 0 |
| actors_off | 41.77 | 0.12 | -2.31 | 95 | 52.13 | 10.18 | 1833 | 718428 | 42 | 694 | 45 | 32640 |
| lod_off | 31.93 | 0.05 | -12.15 | 72 | 42.31 | 10.23 | 1833 | 532028 | 46 | 693 | 45 | 0 |
| treelod_off | 43.60 | 0.05 | -0.48 | 99 | 54.26 | 10.48 | 1849 | 743101 | 46 | 730 | 29 | 32640 |
| grass_off | 44.12 | 0.02 | 0.05 | 100 | 54.72 | 10.40 | 1878 | 747259 | 47 | 731 | 0 | 32640 |
| water_off | 43.83 | 0.05 | -0.25 | 99 | 54.34 | 10.31 | 1856 | 745477 | 46 | 728 | 22 | 32640 |
| sky_off | 43.59 | 0.11 | -0.49 | 99 | 54.14 | 10.36 | 1877 | 745915 | 46 | 729 | 1 | 32640 |
| blended_off | 41.92 | 0.00 | -2.15 | 95 | 52.12 | 10.03 | 1779 | 725195 | 19 | 602 | 99 | 32640 |
| discard_off | 23.86 | 0.02 | -20.22 | 54 | 33.10 | 9.05 | 1194 | 585476 | 41 | 681 | 684 | 0 |
| tex_tiny | 43.06 | 0.02 | -1.02 | 98 | 53.68 | 10.42 | 1878 | 747259 | 47 | 5 | 0 | 32640 |
| tex_lod_bias | 43.82 | 0.01 | -0.26 | 99 | 54.43 | 10.43 | 1878 | 747259 | 47 | 731 | 0 | 32640 |
| depth_store | 44.82 | 0.11 | 0.74 | 102 | 55.45 | 10.46 | 1878 | 747259 | 47 | 731 | 0 | 32640 |
| no_point_lights | 42.16 | 0.09 | -1.92 | 96 | 51.87 | 9.54 | 1878 | 747259 | 44 | 720 | 0 | 32640 |
| no_point_lights_unlit | 37.66 | 0.04 | -6.42 | 85 | 46.66 | 8.86 | 1878 | 747259 | 44 | 259 | 0 | 32640 |
| flat_no_blend | 32.77 | 0.05 | -11.31 | 74 | 41.87 | 8.91 | 1779 | 725195 | 19 | 0 | 99 | 32640 |
| pl_framewide | 55.84 | 0.06 | 11.76 | 127 | 65.62 | 9.59 | 1878 | 747259 | 43 | 716 | 0 | 32640 |
| terrain_rowmajor | 46.91 | 0.02 | 2.83 | 106 | 57.50 | 10.42 | 1878 | 747259 | 47 | 731 | 0 | 32640 |
| mesh_lod_off | 50.51 | 0.04 | 6.43 | 115 | 59.18 | 8.58 | 1879 | 950344 | 47 | 731 | 0 | 32640 |
| baseline_end | 44.06 | 0.01 | -0.02 | 100 | 54.51 | 10.23 | 1878 | 747259 | 47 | 731 | 0 | 32640 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (2%)
- fragment shading (baseline - flat_frag): 9.48 ms (22%); vertex + raster + HSR floor 34.60 ms
- pixel-proportional work from the 1/4-area viewport: 13.41 ms (30%), rest 30.67 ms
- vertex-bound floor (flat_half_res - clear_only): 28.52 ms
- terrain: +3.06 ms (+7%) [terrain_off]
- full-detail statics: +25.59 ms (+58%) [statics_off]
- actors: +2.31 ms (+5%) [actors_off]
- object LOD: +12.15 ms (+28%) [lod_off]
- tree LOD cards: +0.48 ms (+1%) [treelod_off]
- grass: -0.05 ms (-0%) [grass_off]
- water: +0.25 ms (+1%) [water_off]
- sky + clouds: +0.49 ms (+1%) [sky_off]
- blended (effects): +2.15 ms (+5%) [blended_off]
- all alpha-tested draws: +20.22 ms (+46%) [discard_off]
- discard instruction (vs opaque): +6.18 ms (+14%) [no_discard]
- lighting/fog/grade in lit fragment programs: +5.51 ms (+12%) [unlit_frag]
- normal mapping: +6.96 ms (+16%) [no_normalmap]
- specular: +1.36 ms (+3%) [no_specular]
- terrain layers 2-5: +0.35 ms (+1%) [terrain_1layer]
- texture fetch bandwidth: +1.02 ms (+2%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.26 ms (+1%) [tex_lod_bias]
- point lights (T-P3): +1.92 ms (+4%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +6.42 ms (+15%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +11.31 ms (+26%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +11.76 ms saved (+27%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +2.83 ms saved (+6%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +6.43 ms saved (+15%) [mesh_lod_off]
- run-1 timing method vs clean: 44.12 vs 44.08 ms (+0.05 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.02 ms
- partial-render probe: baseline 32640 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## whiterun_vista

Pose [24500, -30500, 1600] yaw -15.0 pitch -6.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 76764/81920 KB, main 25371/32768 KB; textures 538 (no mips 0, in main 61), meshes in main 30.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 22.69 | 0.02 | 0.00 | 100 | 26.43 | 3.59 | 686 | 402600 | 18 | 486 | 0 | 0 |
| baseline_run1 | 29.63 | 0.10 | 6.94 | 131 | 33.36 | 3.56 | 686 | 402600 | 18 | 486 | 0 | 0 |
| clear_only | 1.06 | 0.01 | -21.63 | 5 | 3.02 | 1.82 | 0 | 0 | 2 | 0 | 686 | 0 |
| flat_frag | 14.06 | 0.01 | -8.63 | 62 | 17.26 | 3.05 | 686 | 402600 | 18 | 0 | 0 | 0 |
| half_res_viewport | 18.78 | 0.01 | -3.91 | 83 | 22.57 | 3.64 | 686 | 402600 | 18 | 486 | 0 | 0 |
| flat_half_res | 13.89 | 0.00 | -8.79 | 61 | 17.10 | 3.06 | 686 | 402600 | 18 | 0 | 0 | 0 |
| no_discard | 17.54 | 0.03 | -5.15 | 77 | 21.28 | 3.59 | 686 | 402600 | 18 | 486 | 0 | 0 |
| unlit_frag | 19.04 | 0.05 | -3.65 | 84 | 22.49 | 3.30 | 686 | 402600 | 18 | 90 | 0 | 0 |
| no_normalmap | 21.92 | 0.05 | -0.77 | 97 | 25.65 | 3.60 | 686 | 402600 | 16 | 460 | 0 | 0 |
| no_specular | 22.61 | 0.01 | -0.08 | 100 | 26.44 | 3.65 | 686 | 402600 | 17 | 486 | 0 | 0 |
| terrain_1layer | 21.10 | 0.07 | -1.59 | 93 | 24.66 | 3.40 | 686 | 402600 | 18 | 130 | 0 | 0 |
| terrain_off | 17.34 | 0.04 | -5.35 | 76 | 20.45 | 2.95 | 476 | 295080 | 17 | 110 | 210 | 0 |
| statics_off | 15.36 | 0.00 | -7.33 | 68 | 18.45 | 2.92 | 318 | 260297 | 14 | 433 | 368 | 0 |
| actors_off | 22.07 | 0.04 | -0.62 | 97 | 25.78 | 3.56 | 663 | 387497 | 14 | 465 | 23 | 0 |
| lod_off | 19.64 | 0.01 | -3.05 | 87 | 23.36 | 3.57 | 650 | 271610 | 17 | 458 | 36 | 0 |
| treelod_off | 21.84 | 0.09 | -0.85 | 96 | 25.58 | 3.57 | 653 | 399396 | 17 | 485 | 33 | 0 |
| grass_off | 22.64 | 0.02 | -0.05 | 100 | 26.42 | 3.63 | 681 | 402210 | 17 | 484 | 5 | 0 |
| water_off | 22.63 | 0.05 | -0.06 | 100 | 26.44 | 3.64 | 680 | 402172 | 17 | 485 | 6 | 0 |
| sky_off | 20.66 | 0.04 | -2.03 | 91 | 24.46 | 3.63 | 685 | 401256 | 17 | 484 | 1 | 0 |
| blended_off | 22.55 | 0.07 | -0.14 | 99 | 26.30 | 3.60 | 675 | 400021 | 15 | 474 | 11 | 0 |
| discard_off | 16.11 | 0.03 | -6.58 | 71 | 19.50 | 3.23 | 495 | 339216 | 13 | 463 | 191 | 0 |
| tex_tiny | 21.88 | 0.01 | -0.81 | 96 | 25.58 | 3.55 | 686 | 402600 | 18 | 5 | 0 | 0 |
| tex_lod_bias | 22.36 | 0.08 | -0.33 | 99 | 26.17 | 3.64 | 686 | 402600 | 18 | 486 | 0 | 0 |
| depth_store | 22.95 | 0.00 | 0.26 | 101 | 26.76 | 3.65 | 686 | 402600 | 18 | 486 | 0 | 32640 |
| no_point_lights | 22.68 | 0.03 | -0.01 | 100 | 26.45 | 3.63 | 686 | 402600 | 18 | 486 | 0 | 0 |
| no_point_lights_unlit | 19.06 | 0.00 | -3.63 | 84 | 22.53 | 3.31 | 686 | 402600 | 18 | 90 | 0 | 0 |
| flat_no_blend | 13.96 | 0.04 | -8.73 | 62 | 17.12 | 3.01 | 675 | 400021 | 15 | 0 | 11 | 0 |
| pl_framewide | 22.71 | 0.03 | 0.02 | 100 | 26.50 | 3.63 | 686 | 402600 | 18 | 486 | 0 | 0 |
| terrain_rowmajor | 23.26 | 0.01 | 0.57 | 103 | 27.07 | 3.64 | 686 | 402600 | 18 | 486 | 0 | 0 |
| mesh_lod_off | 23.56 | 0.06 | 0.87 | 104 | 26.91 | 3.19 | 686 | 443252 | 18 | 486 | 0 | 0 |
| baseline_end | 22.68 | 0.03 | -0.01 | 100 | 26.42 | 3.58 | 686 | 402600 | 18 | 486 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.06 ms (5%)
- fragment shading (baseline - flat_frag): 8.63 ms (38%); vertex + raster + HSR floor 14.06 ms
- pixel-proportional work from the 1/4-area viewport: 5.22 ms (23%), rest 17.47 ms
- vertex-bound floor (flat_half_res - clear_only): 12.84 ms
- terrain: +5.35 ms (+24%) [terrain_off]
- full-detail statics: +7.33 ms (+32%) [statics_off]
- actors: +0.62 ms (+3%) [actors_off]
- object LOD: +3.05 ms (+13%) [lod_off]
- tree LOD cards: +0.85 ms (+4%) [treelod_off]
- grass: +0.05 ms (+0%) [grass_off]
- water: +0.06 ms (+0%) [water_off]
- sky + clouds: +2.03 ms (+9%) [sky_off]
- blended (effects): +0.14 ms (+1%) [blended_off]
- all alpha-tested draws: +6.58 ms (+29%) [discard_off]
- discard instruction (vs opaque): +5.15 ms (+23%) [no_discard]
- lighting/fog/grade in lit fragment programs: +3.65 ms (+16%) [unlit_frag]
- normal mapping: +0.77 ms (+3%) [no_normalmap]
- specular: +0.08 ms (+0%) [no_specular]
- terrain layers 2-5: +1.59 ms (+7%) [terrain_1layer]
- texture fetch bandwidth: +0.81 ms (+4%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.33 ms (+1%) [tex_lod_bias]
- point lights (T-P3): +0.01 ms (+0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +3.63 ms (+16%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +8.73 ms (+38%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.02 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.57 ms saved (+3%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +0.87 ms saved (+4%) [mesh_lod_off]
- run-1 timing method vs clean: 29.63 vs 22.69 ms (+6.94 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.01 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## meadow_grass

Pose [14336, -22528, -3280] yaw 0.0 pitch -8.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 78178/81920 KB, main 24390/32768 KB; textures 568 (no mips 0, in main 54), meshes in main 30.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 22.66 | 0.06 | 0.00 | 100 | 28.26 | 5.46 | 1080 | 342553 | 22 | 428 | 0 | 0 |
| baseline_run1 | 27.69 | 0.07 | 5.04 | 122 | 33.32 | 5.47 | 1080 | 342553 | 22 | 428 | 0 | 0 |
| clear_only | 1.06 | 0.02 | -21.60 | 5 | 4.14 | 2.94 | 0 | 0 | 2 | 0 | 1080 | 0 |
| flat_frag | 13.52 | 0.02 | -9.14 | 60 | 18.42 | 4.74 | 1080 | 342553 | 20 | 0 | 0 | 0 |
| half_res_viewport | 16.99 | 0.01 | -5.67 | 75 | 22.67 | 5.53 | 1080 | 342553 | 22 | 428 | 0 | 0 |
| flat_half_res | 12.62 | 0.01 | -10.04 | 56 | 17.51 | 4.74 | 1080 | 342553 | 20 | 0 | 0 | 0 |
| no_discard | 16.99 | 0.04 | -5.66 | 75 | 22.61 | 5.45 | 1080 | 342553 | 22 | 428 | 0 | 0 |
| unlit_frag | 18.07 | 0.03 | -4.59 | 80 | 23.38 | 5.15 | 1080 | 342553 | 22 | 145 | 0 | 0 |
| no_normalmap | 20.96 | 0.01 | -1.70 | 93 | 26.45 | 5.31 | 1080 | 342553 | 20 | 367 | 0 | 0 |
| no_specular | 22.07 | 0.02 | -0.59 | 97 | 27.68 | 5.47 | 1080 | 342553 | 21 | 428 | 0 | 0 |
| terrain_1layer | 20.44 | 0.05 | -2.22 | 90 | 26.04 | 5.44 | 1080 | 342553 | 22 | 221 | 0 | 0 |
| terrain_off | 19.75 | 0.04 | -2.90 | 87 | 25.14 | 5.22 | 959 | 280601 | 21 | 210 | 121 | 0 |
| statics_off | 14.55 | 0.03 | -8.10 | 64 | 18.52 | 3.82 | 232 | 216472 | 18 | 284 | 848 | 0 |
| actors_off | 21.94 | 0.00 | -0.72 | 97 | 27.52 | 5.42 | 1055 | 323220 | 18 | 406 | 25 | 0 |
| lod_off | 19.38 | 0.01 | -3.28 | 86 | 24.97 | 5.42 | 1046 | 222097 | 21 | 398 | 34 | 0 |
| treelod_off | 22.05 | 0.06 | -0.60 | 97 | 27.69 | 5.47 | 1055 | 338835 | 21 | 427 | 25 | 0 |
| grass_off | 21.03 | 0.01 | -1.63 | 93 | 26.69 | 5.49 | 1068 | 334167 | 21 | 425 | 12 | 0 |
| water_off | 22.63 | 0.02 | -0.02 | 100 | 28.31 | 5.50 | 1071 | 341987 | 19 | 427 | 9 | 0 |
| sky_off | 21.26 | 0.05 | -1.40 | 94 | 26.92 | 5.51 | 1079 | 341209 | 21 | 426 | 1 | 0 |
| blended_off | 22.47 | 0.05 | -0.19 | 99 | 28.12 | 5.48 | 1068 | 340575 | 17 | 411 | 12 | 0 |
| discard_off | 15.69 | 0.01 | -6.97 | 69 | 20.70 | 4.83 | 756 | 282155 | 17 | 382 | 324 | 0 |
| tex_tiny | 21.40 | 0.05 | -1.26 | 94 | 27.08 | 5.51 | 1080 | 342553 | 22 | 5 | 0 | 0 |
| tex_lod_bias | 22.06 | 0.01 | -0.60 | 97 | 27.78 | 5.53 | 1080 | 342553 | 22 | 428 | 0 | 0 |
| depth_store | 22.86 | 0.01 | 0.20 | 101 | 28.51 | 5.50 | 1080 | 342553 | 22 | 428 | 0 | 32640 |
| no_point_lights | 22.62 | 0.04 | -0.04 | 100 | 28.34 | 5.55 | 1080 | 342553 | 22 | 428 | 0 | 0 |
| no_point_lights_unlit | 18.08 | 0.06 | -4.58 | 80 | 23.42 | 5.17 | 1080 | 342553 | 22 | 145 | 0 | 0 |
| flat_no_blend | 13.40 | 0.02 | -9.26 | 59 | 18.29 | 4.73 | 1068 | 340575 | 17 | 0 | 12 | 0 |
| pl_framewide | 22.64 | 0.07 | -0.01 | 100 | 28.32 | 5.52 | 1080 | 342553 | 22 | 428 | 0 | 0 |
| terrain_rowmajor | 23.02 | 0.06 | 0.36 | 102 | 28.69 | 5.51 | 1080 | 342553 | 22 | 428 | 0 | 0 |
| mesh_lod_off | 24.96 | 0.01 | 2.30 | 110 | 29.50 | 4.37 | 1084 | 453839 | 22 | 429 | 0 | 0 |
| baseline_end | 22.64 | 0.05 | -0.01 | 100 | 28.22 | 5.44 | 1080 | 342553 | 22 | 428 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.06 ms (5%)
- fragment shading (baseline - flat_frag): 9.14 ms (40%); vertex + raster + HSR floor 13.52 ms
- pixel-proportional work from the 1/4-area viewport: 7.56 ms (33%), rest 15.10 ms
- vertex-bound floor (flat_half_res - clear_only): 11.56 ms
- terrain: +2.90 ms (+13%) [terrain_off]
- full-detail statics: +8.10 ms (+36%) [statics_off]
- actors: +0.72 ms (+3%) [actors_off]
- object LOD: +3.28 ms (+14%) [lod_off]
- tree LOD cards: +0.60 ms (+3%) [treelod_off]
- grass: +1.63 ms (+7%) [grass_off]
- water: +0.02 ms (+0%) [water_off]
- sky + clouds: +1.40 ms (+6%) [sky_off]
- blended (effects): +0.19 ms (+1%) [blended_off]
- all alpha-tested draws: +6.97 ms (+31%) [discard_off]
- discard instruction (vs opaque): +5.66 ms (+25%) [no_discard]
- lighting/fog/grade in lit fragment programs: +4.59 ms (+20%) [unlit_frag]
- normal mapping: +1.70 ms (+7%) [no_normalmap]
- specular: +0.59 ms (+3%) [no_specular]
- terrain layers 2-5: +2.22 ms (+10%) [terrain_1layer]
- texture fetch bandwidth: +1.26 ms (+6%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.60 ms (+3%) [tex_lod_bias]
- point lights (T-P3): +0.04 ms (+0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +4.58 ms (+20%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +9.26 ms (+41%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): -0.01 ms saved (-0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.36 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +2.30 ms saved (+10%) [mesh_lod_off]
- run-1 timing method vs clean: 27.69 vs 22.66 ms (+5.04 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.01 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_overlook

Pose [17500, -53500, 4600] yaw 30.0 pitch -15.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 79819/81920 KB, main 24870/32768 KB; textures 608 (no mips 0, in main 52), meshes in main 32.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 27.60 | 0.00 | 0.00 | 100 | 33.96 | 6.21 | 1235 | 519882 | 22 | 399 | 0 | 0 |
| baseline_run1 | 27.58 | 0.01 | -0.03 | 100 | 34.02 | 6.29 | 1235 | 519882 | 22 | 399 | 0 | 0 |
| clear_only | 1.06 | 0.01 | -26.54 | 4 | 4.68 | 3.48 | 0 | 0 | 2 | 0 | 1235 | 0 |
| flat_frag | 18.72 | 0.04 | -8.88 | 68 | 24.41 | 5.56 | 1235 | 519882 | 22 | 0 | 0 | 0 |
| half_res_viewport | 22.69 | 0.03 | -4.92 | 82 | 29.13 | 6.29 | 1235 | 519882 | 22 | 399 | 0 | 0 |
| flat_half_res | 17.80 | 0.01 | -9.81 | 64 | 23.47 | 5.49 | 1235 | 519882 | 22 | 0 | 0 | 0 |
| no_discard | 22.03 | 0.02 | -5.57 | 80 | 28.39 | 6.21 | 1235 | 519882 | 22 | 399 | 0 | 0 |
| unlit_frag | 22.43 | 0.03 | -5.17 | 81 | 28.54 | 5.94 | 1235 | 519882 | 22 | 137 | 0 | 0 |
| no_normalmap | 25.50 | 0.03 | -2.10 | 92 | 31.75 | 6.11 | 1235 | 519882 | 20 | 352 | 0 | 0 |
| no_specular | 27.00 | 0.00 | -0.60 | 98 | 33.36 | 6.22 | 1235 | 519882 | 21 | 399 | 0 | 0 |
| terrain_1layer | 25.21 | 0.01 | -2.39 | 91 | 31.50 | 6.13 | 1235 | 519882 | 22 | 207 | 0 | 0 |
| terrain_off | 24.78 | 0.01 | -2.82 | 90 | 30.77 | 5.86 | 1108 | 454858 | 21 | 191 | 127 | 0 |
| statics_off | 16.48 | 0.03 | -11.13 | 60 | 21.06 | 4.41 | 298 | 320728 | 18 | 286 | 937 | 0 |
| actors_off | 27.03 | 0.01 | -0.58 | 98 | 33.40 | 6.20 | 1212 | 504779 | 18 | 378 | 23 | 0 |
| lod_off | 21.61 | 0.03 | -5.99 | 78 | 27.93 | 6.14 | 1182 | 288403 | 21 | 353 | 53 | 0 |
| treelod_off | 25.92 | 0.01 | -1.68 | 94 | 32.21 | 6.13 | 1168 | 514800 | 21 | 398 | 67 | 0 |
| grass_off | 27.54 | 0.00 | -0.06 | 100 | 34.03 | 6.32 | 1233 | 519828 | 21 | 397 | 2 | 0 |
| water_off | 27.47 | 0.01 | -0.13 | 100 | 33.87 | 6.24 | 1216 | 518818 | 19 | 398 | 19 | 0 |
| sky_off | 26.96 | 0.03 | -0.64 | 98 | 33.40 | 6.29 | 1234 | 518538 | 21 | 397 | 1 | 0 |
| blended_off | 27.39 | 0.03 | -0.21 | 99 | 33.82 | 6.25 | 1223 | 517202 | 18 | 385 | 12 | 0 |
| discard_off | 19.56 | 0.01 | -8.04 | 71 | 25.06 | 5.33 | 763 | 428870 | 16 | 357 | 472 | 0 |
| tex_tiny | 26.27 | 0.04 | -1.33 | 95 | 32.76 | 6.32 | 1235 | 519882 | 22 | 5 | 0 | 0 |
| tex_lod_bias | 26.58 | 0.03 | -1.03 | 96 | 33.04 | 6.30 | 1235 | 519882 | 22 | 399 | 0 | 0 |
| depth_store | 27.83 | 0.06 | 0.22 | 101 | 34.28 | 6.30 | 1235 | 519882 | 22 | 399 | 0 | 32640 |
| no_point_lights | 27.58 | 0.01 | -0.02 | 100 | 34.05 | 6.30 | 1235 | 519882 | 22 | 399 | 0 | 0 |
| no_point_lights_unlit | 22.42 | 0.01 | -5.18 | 81 | 28.53 | 5.94 | 1235 | 519882 | 22 | 137 | 0 | 0 |
| flat_no_blend | 18.58 | 0.00 | -9.02 | 67 | 24.18 | 5.45 | 1223 | 517202 | 18 | 0 | 12 | 0 |
| pl_framewide | 27.56 | 0.03 | -0.04 | 100 | 34.03 | 6.31 | 1235 | 519882 | 22 | 399 | 0 | 0 |
| terrain_rowmajor | 28.01 | 0.01 | 0.40 | 101 | 34.51 | 6.34 | 1235 | 519882 | 22 | 399 | 0 | 0 |
| mesh_lod_off | 30.53 | 0.01 | 2.93 | 111 | 35.63 | 4.93 | 1237 | 647869 | 22 | 399 | 0 | 0 |
| baseline_end | 27.58 | 0.01 | -0.03 | 100 | 33.98 | 6.24 | 1235 | 519882 | 22 | 399 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.06 ms (4%)
- fragment shading (baseline - flat_frag): 8.88 ms (32%); vertex + raster + HSR floor 18.72 ms
- pixel-proportional work from the 1/4-area viewport: 6.55 ms (24%), rest 21.05 ms
- vertex-bound floor (flat_half_res - clear_only): 16.74 ms
- terrain: +2.82 ms (+10%) [terrain_off]
- full-detail statics: +11.13 ms (+40%) [statics_off]
- actors: +0.58 ms (+2%) [actors_off]
- object LOD: +5.99 ms (+22%) [lod_off]
- tree LOD cards: +1.68 ms (+6%) [treelod_off]
- grass: +0.06 ms (+0%) [grass_off]
- water: +0.13 ms (+0%) [water_off]
- sky + clouds: +0.64 ms (+2%) [sky_off]
- blended (effects): +0.21 ms (+1%) [blended_off]
- all alpha-tested draws: +8.04 ms (+29%) [discard_off]
- discard instruction (vs opaque): +5.57 ms (+20%) [no_discard]
- lighting/fog/grade in lit fragment programs: +5.17 ms (+19%) [unlit_frag]
- normal mapping: +2.10 ms (+8%) [no_normalmap]
- specular: +0.60 ms (+2%) [no_specular]
- terrain layers 2-5: +2.39 ms (+9%) [terrain_1layer]
- texture fetch bandwidth: +1.33 ms (+5%) [tex_tiny]
- fine mips (coarse LOD bias saves): +1.03 ms (+4%) [tex_lod_bias]
- point lights (T-P3): +0.02 ms (+0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +5.18 ms (+19%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +9.02 ms (+33%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): -0.04 ms saved (-0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.40 ms saved (+1%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +2.93 ms saved (+11%) [mesh_lod_off]
- run-1 timing method vs clean: 27.58 vs 27.60 ms (-0.03 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.03 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_inn

Pose [-285, -168, 118] yaw -60.0 pitch -5.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 77836/81920 KB, main 25491/32768 KB; textures 675 (no mips 0, in main 63), meshes in main 31.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 17.24 | 0.01 | 0.00 | 100 | 20.05 | 2.65 | 438 | 110654 | 26 | 215 | 0 | 0 |
| baseline_run1 | 30.61 | 0.01 | 13.37 | 178 | 33.38 | 2.63 | 438 | 110654 | 26 | 215 | 0 | 0 |
| clear_only | 1.05 | 0.00 | -16.19 | 6 | 2.67 | 1.46 | 0 | 0 | 2 | 0 | 438 | 0 |
| flat_frag | 7.42 | 0.02 | -9.82 | 43 | 9.91 | 2.35 | 438 | 110654 | 26 | 0 | 0 | 0 |
| half_res_viewport | 11.12 | 0.03 | -6.12 | 65 | 13.95 | 2.67 | 438 | 110654 | 26 | 215 | 0 | 0 |
| flat_half_res | 6.88 | 0.00 | -10.36 | 40 | 9.37 | 2.35 | 438 | 110654 | 26 | 0 | 0 | 0 |
| no_discard | 13.52 | 0.01 | -3.72 | 78 | 16.33 | 2.65 | 438 | 110654 | 26 | 215 | 0 | 0 |
| unlit_frag | 8.98 | 0.01 | -8.27 | 52 | 11.69 | 2.57 | 438 | 110654 | 26 | 125 | 0 | 0 |
| no_normalmap | 10.05 | 0.00 | -7.19 | 58 | 12.75 | 2.56 | 438 | 110654 | 25 | 125 | 0 | 0 |
| no_specular | 17.10 | 0.05 | -0.15 | 99 | 19.89 | 2.64 | 438 | 110654 | 25 | 215 | 0 | 0 |
| terrain_1layer | 17.22 | 0.01 | -0.02 | 100 | 20.06 | 2.68 | 438 | 110654 | 26 | 215 | 0 | 0 |
| terrain_off | 17.25 | 0.03 | 0.00 | 100 | 20.05 | 2.65 | 438 | 110654 | 26 | 215 | 0 | 0 |
| statics_off | 10.50 | 0.02 | -6.74 | 61 | 12.43 | 1.78 | 77 | 34344 | 18 | 59 | 361 | 0 |
| actors_off | 15.32 | 0.00 | -1.92 | 89 | 17.91 | 2.44 | 378 | 77542 | 20 | 170 | 60 | 0 |
| lod_off | 17.25 | 0.03 | 0.01 | 100 | 20.07 | 2.67 | 438 | 110654 | 26 | 215 | 0 | 0 |
| treelod_off | 17.23 | 0.01 | -0.01 | 100 | 20.06 | 2.67 | 438 | 110654 | 26 | 215 | 0 | 0 |
| grass_off | 17.24 | 0.02 | -0.01 | 100 | 20.06 | 2.67 | 438 | 110654 | 26 | 215 | 0 | 0 |
| water_off | 17.24 | 0.01 | -0.00 | 100 | 20.06 | 2.66 | 438 | 110654 | 26 | 215 | 0 | 0 |
| sky_off | 17.24 | 0.02 | -0.00 | 100 | 20.06 | 2.68 | 438 | 110654 | 26 | 215 | 0 | 0 |
| blended_off | 14.11 | 0.01 | -3.13 | 82 | 16.78 | 2.52 | 401 | 105558 | 12 | 177 | 37 | 0 |
| discard_off | 14.60 | 0.02 | -2.65 | 85 | 17.27 | 2.53 | 393 | 96815 | 21 | 198 | 45 | 0 |
| tex_tiny | 17.18 | 0.01 | -0.06 | 100 | 19.98 | 2.65 | 438 | 110654 | 26 | 2 | 0 | 0 |
| tex_lod_bias | 17.26 | 0.01 | 0.02 | 100 | 20.08 | 2.66 | 438 | 110654 | 26 | 215 | 0 | 0 |
| depth_store | 17.37 | 0.00 | 0.13 | 101 | 20.21 | 2.68 | 438 | 110654 | 26 | 215 | 0 | 32640 |
| no_point_lights | 11.97 | 0.01 | -5.27 | 69 | 14.51 | 2.38 | 438 | 110654 | 24 | 185 | 0 | 0 |
| no_point_lights_unlit | 7.43 | 0.02 | -9.81 | 43 | 9.82 | 2.24 | 438 | 110654 | 24 | 109 | 0 | 0 |
| flat_no_blend | 6.89 | 0.00 | -10.35 | 40 | 9.29 | 2.24 | 401 | 105558 | 12 | 0 | 37 | 0 |
| pl_framewide | 17.84 | 0.00 | 0.60 | 103 | 20.39 | 2.39 | 438 | 110654 | 23 | 183 | 0 | 0 |
| terrain_rowmajor | 17.23 | 0.01 | -0.01 | 100 | 20.06 | 2.67 | 438 | 110654 | 26 | 215 | 0 | 0 |
| mesh_lod_off | 18.18 | 0.04 | 0.94 | 105 | 20.49 | 2.15 | 438 | 152840 | 26 | 215 | 0 | 0 |
| baseline_end | 17.25 | 0.01 | 0.01 | 100 | 20.04 | 2.63 | 438 | 110654 | 26 | 215 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (6%)
- fragment shading (baseline - flat_frag): 9.82 ms (57%); vertex + raster + HSR floor 7.42 ms
- pixel-proportional work from the 1/4-area viewport: 8.16 ms (47%), rest 9.08 ms
- vertex-bound floor (flat_half_res - clear_only): 5.82 ms
- terrain: -0.00 ms (-0%) [terrain_off]
- full-detail statics: +6.74 ms (+39%) [statics_off]
- actors: +1.92 ms (+11%) [actors_off]
- object LOD: -0.01 ms (-0%) [lod_off]
- tree LOD cards: +0.01 ms (+0%) [treelod_off]
- grass: +0.01 ms (+0%) [grass_off]
- water: +0.00 ms (+0%) [water_off]
- sky + clouds: +0.00 ms (+0%) [sky_off]
- blended (effects): +3.13 ms (+18%) [blended_off]
- all alpha-tested draws: +2.65 ms (+15%) [discard_off]
- discard instruction (vs opaque): +3.72 ms (+22%) [no_discard]
- lighting/fog/grade in lit fragment programs: +8.27 ms (+48%) [unlit_frag]
- normal mapping: +7.19 ms (+42%) [no_normalmap]
- specular: +0.15 ms (+1%) [no_specular]
- terrain layers 2-5: +0.02 ms (+0%) [terrain_1layer]
- texture fetch bandwidth: +0.06 ms (+0%) [tex_tiny]
- fine mips (coarse LOD bias saves): -0.02 ms (-0%) [tex_lod_bias]
- point lights (T-P3): +5.27 ms (+31%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +9.81 ms (+57%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +10.35 ms (+60%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.60 ms saved (+3%) [pl_framewide]
- E6 terrain band index order (row-major minus band): -0.01 ms saved (-0%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +0.94 ms saved (+5%) [mesh_lod_off]
- run-1 timing method vs clean: 30.61 vs 17.24 ms (+13.37 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.01 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## Summary

| pose | baseline ms | floor ms | fragment ms | pixel-proportional ms |
|---|---:|---:|---:|---:|
| riverwood_bridge | 44.08 | 1.05 | 9.48 | 13.41 |
| whiterun_vista | 22.69 | 1.06 | 8.63 | 5.22 |
| meadow_grass | 22.66 | 1.06 | 9.14 | 7.56 |
| riverwood_overlook | 27.60 | 1.06 | 8.88 | 6.55 |
| riverwood_inn | 17.24 | 1.05 | 9.82 | 8.16 |
