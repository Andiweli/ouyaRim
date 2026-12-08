# GPU attribution matrix

Label: **HARDWARE**; build fe290ed; 200 rows.

Samples per row 16, warm-up 6 frames, passes 2, run time 237.8 s.

GPU time = sampled frame, sceGxmEndScene -> fragment done, median per row, then median over passes (`clean` timing: vblank 0, display queue drained, GPU idle at scene start). Scene = sceGxmBeginScene -> done (includes vertex work overlapped with CPU submission). Spread = max - min over passes.


## riverwood_bridge

Pose [21600, -45600, -3] yaw 20.0 pitch 0.0 hour 12.0, settled at frame 156. GPU memory: CDRAM 76475/81920 KB, main 23152/32768 KB; textures 486 (no mips 0, in main 45), meshes in main 29.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 68.42 | 0.09 | 0.00 | 100 | 75.27 | 6.66 | 1858 | 912451 | 43 | 695 | 0 | 32640 |
| baseline_run1 | 68.45 | 0.03 | 0.03 | 100 | 75.39 | 6.72 | 1858 | 912451 | 43 | 695 | 0 | 32640 |
| clear_only | 1.05 | 0.00 | -67.37 | 2 | 4.12 | 2.92 | 0 | 0 | 2 | 0 | 1858 | 0 |
| flat_frag | 58.93 | 0.08 | -9.49 | 86 | 64.93 | 5.82 | 1858 | 912451 | 35 | 0 | 0 | 32640 |
| half_res_viewport | 51.98 | 0.20 | -16.44 | 76 | 58.99 | 6.83 | 1858 | 912451 | 43 | 695 | 0 | 32640 |
| flat_half_res | 47.00 | 0.11 | -21.43 | 69 | 53.00 | 5.81 | 1858 | 912451 | 35 | 0 | 0 | 32640 |
| no_discard | 64.50 | 0.05 | -3.93 | 94 | 71.44 | 6.73 | 1858 | 912451 | 43 | 695 | 0 | 32640 |
| unlit_frag | 62.79 | 0.03 | -5.63 | 92 | 69.38 | 6.38 | 1858 | 912451 | 43 | 247 | 0 | 32640 |
| no_normalmap | 54.28 | 0.01 | -14.14 | 79 | 61.13 | 6.68 | 1858 | 912451 | 42 | 623 | 0 | 32640 |
| no_specular | 68.47 | 0.08 | 0.04 | 100 | 75.51 | 6.86 | 1858 | 912451 | 43 | 695 | 0 | 32640 |
| terrain_1layer | 68.20 | 0.04 | -0.22 | 100 | 74.85 | 6.49 | 1858 | 912451 | 43 | 328 | 0 | 32640 |
| terrain_off | 65.50 | 0.11 | -2.93 | 96 | 71.79 | 6.13 | 1660 | 811075 | 42 | 310 | 198 | 32640 |
| statics_off | 18.80 | 0.01 | -49.63 | 27 | 23.25 | 4.29 | 400 | 332786 | 30 | 537 | 1458 | 0 |
| actors_off | 65.83 | 0.17 | -2.60 | 96 | 72.63 | 6.67 | 1813 | 883620 | 38 | 658 | 45 | 32640 |
| lod_off | 56.26 | 0.04 | -12.17 | 82 | 63.15 | 6.73 | 1827 | 734913 | 42 | 677 | 31 | 32640 |
| treelod_off | 67.92 | 0.16 | -0.51 | 99 | 74.84 | 6.75 | 1829 | 908293 | 42 | 694 | 29 | 32640 |
| grass_off | 68.49 | 0.04 | 0.07 | 100 | 75.49 | 6.84 | 1858 | 912451 | 43 | 695 | 0 | 32640 |
| water_off | 68.24 | 0.01 | -0.18 | 100 | 75.21 | 6.79 | 1843 | 910869 | 42 | 693 | 15 | 32640 |
| sky_off | 67.82 | 0.09 | -0.60 | 99 | 74.81 | 6.84 | 1857 | 911107 | 42 | 693 | 1 | 32640 |
| blended_off | 66.16 | 0.08 | -2.26 | 97 | 72.81 | 6.48 | 1759 | 890387 | 15 | 566 | 99 | 32640 |
| discard_off | 40.10 | 0.04 | -28.33 | 59 | 45.85 | 5.58 | 1173 | 665993 | 39 | 648 | 685 | 32640 |
| tex_tiny | 67.48 | 0.11 | -0.94 | 99 | 74.40 | 6.79 | 1858 | 912451 | 43 | 5 | 0 | 32640 |
| tex_lod_bias | 68.19 | 0.04 | -0.23 | 100 | 75.20 | 6.86 | 1858 | 912451 | 43 | 695 | 0 | 32640 |
| depth_store | 69.00 | 0.09 | 0.57 | 101 | 76.02 | 6.84 | 1858 | 912451 | 43 | 695 | 0 | 32640 |
| baseline_end | 68.50 | 0.05 | 0.07 | 100 | 75.27 | 6.64 | 1858 | 912451 | 43 | 695 | 0 | 32640 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (2%)
- fragment shading (baseline - flat_frag): 9.49 ms (14%); vertex + raster + HSR floor 58.93 ms
- pixel-proportional work from the 1/4-area viewport: 21.92 ms (32%), rest 46.50 ms
- vertex-bound floor (flat_half_res - clear_only): 45.95 ms
- terrain: +2.93 ms (+4%) [terrain_off]
- full-detail statics: +49.63 ms (+73%) [statics_off]
- actors: +2.60 ms (+4%) [actors_off]
- object LOD: +12.17 ms (+18%) [lod_off]
- tree LOD cards: +0.51 ms (+1%) [treelod_off]
- grass: -0.07 ms (-0%) [grass_off]
- water: +0.18 ms (+0%) [water_off]
- sky + clouds: +0.60 ms (+1%) [sky_off]
- blended (effects): +2.26 ms (+3%) [blended_off]
- all alpha-tested draws: +28.33 ms (+41%) [discard_off]
- discard instruction (vs opaque): +3.93 ms (+6%) [no_discard]
- lighting/fog/grade in lit fragment programs: +5.63 ms (+8%) [unlit_frag]
- normal mapping: +14.14 ms (+21%) [no_normalmap]
- specular: -0.04 ms (-0%) [no_specular]
- terrain layers 2-5: +0.22 ms (+0%) [terrain_1layer]
- texture fetch bandwidth: +0.94 ms (+1%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.23 ms (+0%) [tex_lod_bias]
- run-1 timing method vs clean: 68.45 vs 68.42 ms (+0.03 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.07 ms
- partial-render probe: baseline 32640 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## whiterun_vista

Pose [24500, -30500, 1600] yaw -15.0 pitch -6.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 76628/81920 KB, main 23152/32768 KB; textures 486 (no mips 0, in main 45), meshes in main 29.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 23.31 | 0.05 | 0.00 | 100 | 26.38 | 2.91 | 673 | 411530 | 18 | 470 | 0 | 0 |
| baseline_run1 | 30.25 | 0.02 | 6.94 | 130 | 33.28 | 2.89 | 673 | 411530 | 18 | 470 | 0 | 0 |
| clear_only | 1.05 | 0.01 | -22.25 | 5 | 2.48 | 1.27 | 0 | 0 | 2 | 0 | 673 | 0 |
| flat_frag | 15.13 | 0.03 | -8.18 | 65 | 17.67 | 2.37 | 673 | 411530 | 18 | 0 | 0 | 0 |
| half_res_viewport | 19.74 | 0.00 | -3.56 | 85 | 22.87 | 2.97 | 673 | 411530 | 18 | 470 | 0 | 0 |
| flat_half_res | 14.88 | 0.03 | -8.43 | 64 | 17.41 | 2.38 | 673 | 411530 | 18 | 0 | 0 | 0 |
| no_discard | 18.84 | 0.03 | -4.46 | 81 | 21.91 | 2.92 | 673 | 411530 | 18 | 470 | 0 | 0 |
| unlit_frag | 19.58 | 0.06 | -3.73 | 84 | 22.32 | 2.58 | 673 | 411530 | 18 | 85 | 0 | 0 |
| no_normalmap | 22.35 | 0.04 | -0.96 | 96 | 25.44 | 2.92 | 673 | 411530 | 16 | 444 | 0 | 0 |
| no_specular | 23.29 | 0.07 | -0.02 | 100 | 26.40 | 2.95 | 673 | 411530 | 17 | 470 | 0 | 0 |
| terrain_1layer | 21.63 | 0.03 | -1.67 | 93 | 24.44 | 2.65 | 673 | 411530 | 18 | 118 | 0 | 0 |
| terrain_off | 17.40 | 0.08 | -5.91 | 75 | 19.82 | 2.25 | 463 | 304010 | 17 | 96 | 210 | 0 |
| statics_off | 15.10 | 0.04 | -8.21 | 65 | 17.53 | 2.29 | 305 | 228575 | 14 | 417 | 368 | 0 |
| actors_off | 22.78 | 0.06 | -0.53 | 98 | 25.81 | 2.87 | 650 | 396427 | 14 | 449 | 23 | 0 |
| lod_off | 21.22 | 0.03 | -2.09 | 91 | 24.30 | 2.91 | 648 | 312234 | 17 | 456 | 25 | 0 |
| treelod_off | 22.71 | 0.00 | -0.60 | 97 | 25.76 | 2.88 | 640 | 408326 | 17 | 469 | 33 | 0 |
| grass_off | 23.31 | 0.00 | 0.01 | 100 | 26.40 | 2.95 | 668 | 411140 | 17 | 468 | 5 | 0 |
| water_off | 23.31 | 0.08 | 0.01 | 100 | 26.41 | 2.95 | 669 | 411130 | 17 | 469 | 4 | 0 |
| sky_off | 21.58 | 0.12 | -1.73 | 93 | 24.70 | 2.96 | 672 | 410186 | 17 | 468 | 1 | 0 |
| blended_off | 23.23 | 0.05 | -0.08 | 100 | 26.34 | 2.92 | 662 | 408951 | 15 | 458 | 11 | 0 |
| discard_off | 16.52 | 0.01 | -6.79 | 71 | 19.26 | 2.57 | 482 | 331177 | 13 | 447 | 191 | 0 |
| tex_tiny | 22.47 | 0.02 | -0.84 | 96 | 25.47 | 2.84 | 673 | 411530 | 18 | 5 | 0 | 0 |
| tex_lod_bias | 22.91 | 0.04 | -0.40 | 98 | 26.04 | 3.00 | 673 | 411530 | 18 | 470 | 0 | 0 |
| depth_store | 23.55 | 0.01 | 0.25 | 101 | 26.68 | 2.96 | 673 | 411530 | 18 | 470 | 0 | 32640 |
| baseline_end | 23.32 | 0.02 | 0.02 | 100 | 26.39 | 2.90 | 673 | 411530 | 18 | 470 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (5%)
- fragment shading (baseline - flat_frag): 8.18 ms (35%); vertex + raster + HSR floor 15.13 ms
- pixel-proportional work from the 1/4-area viewport: 4.75 ms (20%), rest 18.56 ms
- vertex-bound floor (flat_half_res - clear_only): 13.83 ms
- terrain: +5.91 ms (+25%) [terrain_off]
- full-detail statics: +8.21 ms (+35%) [statics_off]
- actors: +0.53 ms (+2%) [actors_off]
- object LOD: +2.09 ms (+9%) [lod_off]
- tree LOD cards: +0.60 ms (+3%) [treelod_off]
- grass: -0.01 ms (-0%) [grass_off]
- water: -0.01 ms (-0%) [water_off]
- sky + clouds: +1.73 ms (+7%) [sky_off]
- blended (effects): +0.08 ms (+0%) [blended_off]
- all alpha-tested draws: +6.79 ms (+29%) [discard_off]
- discard instruction (vs opaque): +4.46 ms (+19%) [no_discard]
- lighting/fog/grade in lit fragment programs: +3.73 ms (+16%) [unlit_frag]
- normal mapping: +0.96 ms (+4%) [no_normalmap]
- specular: +0.02 ms (+0%) [no_specular]
- terrain layers 2-5: +1.67 ms (+7%) [terrain_1layer]
- texture fetch bandwidth: +0.84 ms (+4%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.40 ms (+2%) [tex_lod_bias]
- run-1 timing method vs clean: 30.25 vs 23.31 ms (+6.94 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.02 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## meadow_grass

Pose [14336, -22528, -3280] yaw 0.0 pitch -8.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 76834/81920 KB, main 23572/32768 KB; textures 515 (no mips 0, in main 41), meshes in main 30.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 24.84 | 0.06 | 0.00 | 100 | 28.98 | 3.98 | 1072 | 423888 | 22 | 413 | 0 | 0 |
| baseline_run1 | 29.30 | 0.07 | 4.46 | 118 | 33.39 | 3.97 | 1072 | 423888 | 22 | 413 | 0 | 0 |
| clear_only | 1.05 | 0.01 | -23.79 | 4 | 2.90 | 1.70 | 0 | 0 | 2 | 0 | 1072 | 0 |
| flat_frag | 15.72 | 0.09 | -9.12 | 63 | 19.26 | 3.36 | 1072 | 423888 | 20 | 0 | 0 | 0 |
| half_res_viewport | 18.88 | 0.00 | -5.97 | 76 | 23.08 | 4.06 | 1072 | 423888 | 22 | 413 | 0 | 0 |
| flat_half_res | 14.55 | 0.02 | -10.29 | 59 | 18.06 | 3.35 | 1072 | 423888 | 20 | 0 | 0 | 0 |
| no_discard | 19.31 | 0.01 | -5.53 | 78 | 23.47 | 3.99 | 1072 | 423888 | 22 | 413 | 0 | 0 |
| unlit_frag | 19.84 | 0.00 | -5.00 | 80 | 23.71 | 3.72 | 1072 | 423888 | 22 | 147 | 0 | 0 |
| no_normalmap | 22.67 | 0.08 | -2.18 | 91 | 26.73 | 3.90 | 1072 | 423888 | 20 | 352 | 0 | 0 |
| no_specular | 24.14 | 0.11 | -0.70 | 97 | 28.26 | 3.97 | 1072 | 423888 | 21 | 413 | 0 | 0 |
| terrain_1layer | 22.64 | 0.04 | -2.21 | 91 | 26.68 | 3.87 | 1072 | 423888 | 22 | 215 | 0 | 0 |
| terrain_off | 21.76 | 0.08 | -3.08 | 88 | 25.54 | 3.63 | 951 | 361936 | 21 | 196 | 121 | 0 |
| statics_off | 14.08 | 0.04 | -10.76 | 57 | 16.68 | 2.45 | 220 | 186521 | 18 | 268 | 852 | 0 |
| actors_off | 24.10 | 0.05 | -0.75 | 97 | 28.26 | 3.97 | 1047 | 404555 | 18 | 391 | 25 | 0 |
| lod_off | 22.37 | 0.02 | -2.47 | 90 | 26.52 | 4.01 | 1047 | 333347 | 21 | 399 | 25 | 0 |
| treelod_off | 24.46 | 0.02 | -0.38 | 98 | 28.61 | 4.01 | 1047 | 420170 | 21 | 412 | 25 | 0 |
| grass_off | 23.33 | 0.01 | -1.52 | 94 | 27.54 | 4.04 | 1060 | 415502 | 21 | 410 | 12 | 0 |
| water_off | 24.79 | 0.04 | -0.05 | 100 | 28.97 | 4.01 | 1066 | 423358 | 19 | 411 | 6 | 0 |
| sky_off | 23.77 | 0.02 | -1.08 | 96 | 27.99 | 4.06 | 1071 | 422544 | 21 | 411 | 1 | 0 |
| blended_off | 24.70 | 0.03 | -0.14 | 99 | 28.86 | 4.03 | 1060 | 421910 | 17 | 396 | 12 | 0 |
| discard_off | 16.72 | 0.00 | -8.12 | 67 | 20.27 | 3.40 | 745 | 317980 | 17 | 366 | 327 | 0 |
| tex_tiny | 23.80 | 0.04 | -1.04 | 96 | 27.98 | 4.01 | 1072 | 423888 | 22 | 5 | 0 | 0 |
| tex_lod_bias | 24.32 | 0.10 | -0.53 | 98 | 28.59 | 4.08 | 1072 | 423888 | 22 | 413 | 0 | 0 |
| depth_store | 25.09 | 0.04 | 0.24 | 101 | 29.36 | 4.14 | 1072 | 423888 | 22 | 413 | 0 | 32640 |
| baseline_end | 24.87 | 0.03 | 0.03 | 100 | 29.01 | 3.97 | 1072 | 423888 | 22 | 413 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (4%)
- fragment shading (baseline - flat_frag): 9.12 ms (37%); vertex + raster + HSR floor 15.72 ms
- pixel-proportional work from the 1/4-area viewport: 7.96 ms (32%), rest 16.89 ms
- vertex-bound floor (flat_half_res - clear_only): 13.50 ms
- terrain: +3.08 ms (+12%) [terrain_off]
- full-detail statics: +10.76 ms (+43%) [statics_off]
- actors: +0.75 ms (+3%) [actors_off]
- object LOD: +2.47 ms (+10%) [lod_off]
- tree LOD cards: +0.38 ms (+2%) [treelod_off]
- grass: +1.52 ms (+6%) [grass_off]
- water: +0.05 ms (+0%) [water_off]
- sky + clouds: +1.08 ms (+4%) [sky_off]
- blended (effects): +0.14 ms (+1%) [blended_off]
- all alpha-tested draws: +8.12 ms (+33%) [discard_off]
- discard instruction (vs opaque): +5.53 ms (+22%) [no_discard]
- lighting/fog/grade in lit fragment programs: +5.00 ms (+20%) [unlit_frag]
- normal mapping: +2.18 ms (+9%) [no_normalmap]
- specular: +0.70 ms (+3%) [no_specular]
- terrain layers 2-5: +2.21 ms (+9%) [terrain_1layer]
- texture fetch bandwidth: +1.04 ms (+4%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.53 ms (+2%) [tex_lod_bias]
- run-1 timing method vs clean: 29.30 vs 24.84 ms (+4.46 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.03 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_overlook

Pose [17500, -53500, 4600] yaw 30.0 pitch -15.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 78378/81920 KB, main 24393/32768 KB; textures 554 (no mips 0, in main 41), meshes in main 34.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 30.77 | 0.01 | 0.00 | 100 | 35.29 | 4.39 | 1218 | 606022 | 22 | 371 | 0 | 0 |
| baseline_run1 | 30.74 | 0.03 | -0.03 | 100 | 35.30 | 4.42 | 1218 | 606022 | 22 | 371 | 0 | 0 |
| clear_only | 1.06 | 0.00 | -29.71 | 3 | 3.09 | 1.88 | 0 | 0 | 2 | 0 | 1218 | 0 |
| flat_frag | 21.77 | 0.01 | -9.00 | 71 | 25.71 | 3.77 | 1218 | 606022 | 22 | 0 | 0 | 0 |
| half_res_viewport | 25.37 | 0.08 | -5.40 | 82 | 30.03 | 4.50 | 1218 | 606022 | 22 | 371 | 0 | 0 |
| flat_half_res | 20.64 | 0.05 | -10.12 | 67 | 24.56 | 3.75 | 1218 | 606022 | 22 | 0 | 0 | 0 |
| no_discard | 25.36 | 0.01 | -5.41 | 82 | 29.90 | 4.39 | 1218 | 606022 | 22 | 371 | 0 | 0 |
| unlit_frag | 25.37 | 0.01 | -5.40 | 82 | 29.63 | 4.10 | 1218 | 606022 | 22 | 124 | 0 | 0 |
| no_normalmap | 27.90 | 0.01 | -2.87 | 91 | 32.39 | 4.32 | 1218 | 606022 | 20 | 324 | 0 | 0 |
| no_specular | 29.93 | 0.00 | -0.84 | 97 | 34.47 | 4.39 | 1218 | 606022 | 21 | 371 | 0 | 0 |
| terrain_1layer | 28.21 | 0.00 | -2.56 | 92 | 32.68 | 4.31 | 1218 | 606022 | 22 | 184 | 0 | 0 |
| terrain_off | 27.24 | 0.01 | -3.53 | 89 | 31.44 | 4.04 | 1091 | 540998 | 21 | 172 | 127 | 0 |
| statics_off | 16.58 | 0.02 | -14.19 | 54 | 19.46 | 2.74 | 279 | 278881 | 18 | 258 | 939 | 0 |
| actors_off | 30.06 | 0.01 | -0.71 | 98 | 34.61 | 4.39 | 1195 | 590919 | 18 | 350 | 23 | 0 |
| lod_off | 25.18 | 0.02 | -5.59 | 82 | 29.69 | 4.36 | 1179 | 416236 | 21 | 345 | 39 | 0 |
| treelod_off | 29.04 | 0.02 | -1.73 | 94 | 33.53 | 4.34 | 1151 | 600940 | 21 | 370 | 67 | 0 |
| grass_off | 30.74 | 0.00 | -0.03 | 100 | 35.37 | 4.46 | 1216 | 605968 | 21 | 369 | 2 | 0 |
| water_off | 30.52 | 0.03 | -0.25 | 99 | 35.09 | 4.43 | 1204 | 605112 | 19 | 369 | 14 | 0 |
| sky_off | 30.10 | 0.05 | -0.67 | 98 | 34.73 | 4.48 | 1217 | 604678 | 21 | 369 | 1 | 0 |
| blended_off | 30.52 | 0.00 | -0.25 | 99 | 35.09 | 4.44 | 1206 | 603342 | 18 | 357 | 12 | 0 |
| discard_off | 21.37 | 0.07 | -9.40 | 69 | 25.11 | 3.58 | 744 | 467002 | 16 | 329 | 474 | 0 |
| tex_tiny | 29.40 | 0.01 | -1.37 | 96 | 34.02 | 4.47 | 1218 | 606022 | 22 | 5 | 0 | 0 |
| tex_lod_bias | 29.70 | 0.05 | -1.07 | 97 | 34.34 | 4.48 | 1218 | 606022 | 22 | 371 | 0 | 0 |
| depth_store | 30.99 | 0.00 | 0.22 | 101 | 35.64 | 4.48 | 1218 | 606022 | 22 | 371 | 0 | 32640 |
| baseline_end | 30.76 | 0.07 | -0.01 | 100 | 35.31 | 4.37 | 1218 | 606022 | 22 | 371 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.06 ms (3%)
- fragment shading (baseline - flat_frag): 9.00 ms (29%); vertex + raster + HSR floor 21.77 ms
- pixel-proportional work from the 1/4-area viewport: 7.20 ms (23%), rest 23.57 ms
- vertex-bound floor (flat_half_res - clear_only): 19.59 ms
- terrain: +3.53 ms (+11%) [terrain_off]
- full-detail statics: +14.19 ms (+46%) [statics_off]
- actors: +0.71 ms (+2%) [actors_off]
- object LOD: +5.59 ms (+18%) [lod_off]
- tree LOD cards: +1.73 ms (+6%) [treelod_off]
- grass: +0.03 ms (+0%) [grass_off]
- water: +0.25 ms (+1%) [water_off]
- sky + clouds: +0.67 ms (+2%) [sky_off]
- blended (effects): +0.25 ms (+1%) [blended_off]
- all alpha-tested draws: +9.40 ms (+31%) [discard_off]
- discard instruction (vs opaque): +5.41 ms (+18%) [no_discard]
- lighting/fog/grade in lit fragment programs: +5.40 ms (+18%) [unlit_frag]
- normal mapping: +2.87 ms (+9%) [no_normalmap]
- specular: +0.84 ms (+3%) [no_specular]
- terrain layers 2-5: +2.56 ms (+8%) [terrain_1layer]
- texture fetch bandwidth: +1.37 ms (+4%) [tex_tiny]
- fine mips (coarse LOD bias saves): +1.07 ms (+3%) [tex_lod_bias]
- run-1 timing method vs clean: 30.74 vs 30.77 ms (-0.03 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.01 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## Summary

| pose | baseline ms | floor ms | fragment ms | pixel-proportional ms |
|---|---:|---:|---:|---:|
| riverwood_bridge | 68.42 | 1.05 | 9.49 | 21.92 |
| whiterun_vista | 23.31 | 1.05 | 8.18 | 4.75 |
| meadow_grass | 24.84 | 1.05 | 9.12 | 7.96 |
| riverwood_overlook | 30.77 | 1.06 | 9.00 | 7.20 |
