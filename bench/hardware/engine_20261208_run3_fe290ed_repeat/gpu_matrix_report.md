# GPU attribution matrix

Label: **HARDWARE**; build fe290ed; 200 rows.

Samples per row 16, warm-up 6 frames, passes 2, run time 231.5 s.

GPU time = sampled frame, sceGxmEndScene -> fragment done, median per row, then median over passes (`clean` timing: vblank 0, display queue drained, GPU idle at scene start). Scene = sceGxmBeginScene -> done (includes vertex work overlapped with CPU submission). Spread = max - min over passes.


## riverwood_bridge

Pose [21600, -45600, -3] yaw 20.0 pitch 0.0 hour 12.0, settled at frame 153. GPU memory: CDRAM 75866/81920 KB, main 24906/32768 KB; textures 482 (no mips 0, in main 49), meshes in main 29.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 68.19 | 0.06 | 0.00 | 100 | 75.11 | 6.73 | 1858 | 912451 | 43 | 696 | 0 | 32640 |
| baseline_run1 | 68.17 | 0.03 | -0.02 | 100 | 75.18 | 6.83 | 1858 | 912451 | 43 | 696 | 0 | 32640 |
| clear_only | 1.05 | 0.00 | -67.14 | 2 | 4.12 | 2.91 | 0 | 0 | 2 | 0 | 1858 | 0 |
| flat_frag | 58.13 | 0.04 | -10.06 | 85 | 64.33 | 6.03 | 1858 | 912451 | 35 | 0 | 0 | 32640 |
| half_res_viewport | 53.34 | 0.01 | -14.86 | 78 | 60.51 | 7.07 | 1858 | 912451 | 43 | 696 | 0 | 32640 |
| flat_half_res | 47.96 | 0.06 | -20.23 | 70 | 54.18 | 6.06 | 1858 | 912451 | 35 | 0 | 0 | 32640 |
| no_discard | 64.11 | 0.02 | -4.08 | 94 | 71.23 | 6.95 | 1858 | 912451 | 43 | 696 | 0 | 32640 |
| unlit_frag | 62.01 | 0.04 | -6.18 | 91 | 68.76 | 6.59 | 1858 | 912451 | 43 | 247 | 0 | 32640 |
| no_normalmap | 54.87 | 0.05 | -13.32 | 80 | 61.90 | 6.84 | 1858 | 912451 | 41 | 624 | 0 | 32640 |
| no_specular | 68.14 | 0.04 | -0.05 | 100 | 75.43 | 7.11 | 1858 | 912451 | 43 | 696 | 0 | 32640 |
| terrain_1layer | 67.85 | 0.03 | -0.34 | 100 | 74.82 | 6.77 | 1858 | 912451 | 43 | 328 | 0 | 32640 |
| terrain_off | 64.61 | 0.20 | -3.58 | 95 | 71.12 | 6.37 | 1660 | 811075 | 42 | 311 | 198 | 32640 |
| statics_off | 18.24 | 0.01 | -49.95 | 27 | 22.69 | 4.29 | 400 | 332786 | 30 | 537 | 1458 | 0 |
| actors_off | 65.44 | 0.00 | -2.75 | 96 | 72.56 | 6.88 | 1813 | 883620 | 38 | 659 | 45 | 32640 |
| lod_off | 57.30 | 0.01 | -10.89 | 84 | 64.44 | 6.98 | 1827 | 734913 | 42 | 677 | 31 | 32640 |
| treelod_off | 67.69 | 0.05 | -0.50 | 99 | 74.86 | 7.00 | 1829 | 908293 | 42 | 695 | 29 | 32640 |
| grass_off | 68.21 | 0.13 | 0.02 | 100 | 75.43 | 7.07 | 1858 | 912451 | 43 | 696 | 0 | 32640 |
| water_off | 67.99 | 0.05 | -0.20 | 100 | 75.27 | 7.04 | 1843 | 910869 | 42 | 694 | 15 | 32640 |
| sky_off | 67.59 | 0.09 | -0.60 | 99 | 74.81 | 7.08 | 1857 | 911107 | 42 | 694 | 1 | 32640 |
| blended_off | 65.99 | 0.00 | -2.20 | 97 | 72.88 | 6.71 | 1759 | 890387 | 15 | 567 | 99 | 32640 |
| discard_off | 39.87 | 0.04 | -28.32 | 58 | 45.79 | 5.77 | 1173 | 665993 | 39 | 649 | 685 | 32640 |
| tex_tiny | 67.09 | 0.05 | -1.10 | 98 | 74.18 | 6.92 | 1858 | 912451 | 43 | 5 | 0 | 32640 |
| tex_lod_bias | 67.84 | 0.10 | -0.35 | 99 | 75.08 | 7.07 | 1858 | 912451 | 43 | 696 | 0 | 32640 |
| depth_store | 68.77 | 0.03 | 0.58 | 101 | 76.00 | 7.08 | 1858 | 912451 | 43 | 696 | 0 | 32640 |
| baseline_end | 68.24 | 0.01 | 0.05 | 100 | 75.12 | 6.73 | 1858 | 912451 | 43 | 696 | 0 | 32640 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (2%)
- fragment shading (baseline - flat_frag): 10.06 ms (15%); vertex + raster + HSR floor 58.13 ms
- pixel-proportional work from the 1/4-area viewport: 19.81 ms (29%), rest 48.38 ms
- vertex-bound floor (flat_half_res - clear_only): 46.91 ms
- terrain: +3.58 ms (+5%) [terrain_off]
- full-detail statics: +49.95 ms (+73%) [statics_off]
- actors: +2.75 ms (+4%) [actors_off]
- object LOD: +10.89 ms (+16%) [lod_off]
- tree LOD cards: +0.50 ms (+1%) [treelod_off]
- grass: -0.02 ms (-0%) [grass_off]
- water: +0.20 ms (+0%) [water_off]
- sky + clouds: +0.60 ms (+1%) [sky_off]
- blended (effects): +2.20 ms (+3%) [blended_off]
- all alpha-tested draws: +28.32 ms (+42%) [discard_off]
- discard instruction (vs opaque): +4.08 ms (+6%) [no_discard]
- lighting/fog/grade in lit fragment programs: +6.18 ms (+9%) [unlit_frag]
- normal mapping: +13.32 ms (+20%) [no_normalmap]
- specular: +0.05 ms (+0%) [no_specular]
- terrain layers 2-5: +0.34 ms (+0%) [terrain_1layer]
- texture fetch bandwidth: +1.10 ms (+2%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.35 ms (+1%) [tex_lod_bias]
- run-1 timing method vs clean: 68.17 vs 68.19 ms (-0.02 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.05 ms
- partial-render probe: baseline 32640 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## whiterun_vista

Pose [24500, -30500, 1600] yaw -15.0 pitch -6.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 76018/81920 KB, main 24906/32768 KB; textures 482 (no mips 0, in main 49), meshes in main 29.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 23.27 | 0.06 | 0.00 | 100 | 26.35 | 2.92 | 673 | 411530 | 18 | 475 | 0 | 0 |
| baseline_run1 | 30.31 | 0.03 | 7.04 | 130 | 33.36 | 2.89 | 673 | 411530 | 18 | 475 | 0 | 0 |
| clear_only | 1.06 | 0.01 | -22.21 | 5 | 2.48 | 1.27 | 0 | 0 | 2 | 0 | 673 | 0 |
| flat_frag | 14.86 | 0.06 | -8.41 | 64 | 17.47 | 2.46 | 673 | 411530 | 18 | 0 | 0 | 0 |
| half_res_viewport | 19.39 | 0.01 | -3.88 | 83 | 22.58 | 3.03 | 673 | 411530 | 18 | 475 | 0 | 0 |
| flat_half_res | 14.54 | 0.03 | -8.73 | 62 | 17.14 | 2.45 | 673 | 411530 | 18 | 0 | 0 | 0 |
| no_discard | 18.48 | 0.08 | -4.79 | 79 | 21.61 | 2.98 | 673 | 411530 | 18 | 475 | 0 | 0 |
| unlit_frag | 19.41 | 0.03 | -3.86 | 83 | 22.24 | 2.64 | 673 | 411530 | 18 | 84 | 0 | 0 |
| no_normalmap | 22.36 | 0.04 | -0.91 | 96 | 25.44 | 2.95 | 673 | 411530 | 16 | 449 | 0 | 0 |
| no_specular | 23.21 | 0.10 | -0.06 | 100 | 26.38 | 3.00 | 673 | 411530 | 17 | 475 | 0 | 0 |
| terrain_1layer | 21.59 | 0.08 | -1.68 | 93 | 24.47 | 2.71 | 673 | 411530 | 18 | 117 | 0 | 0 |
| terrain_off | 17.17 | 0.02 | -6.10 | 74 | 19.67 | 2.31 | 463 | 304010 | 17 | 96 | 210 | 0 |
| statics_off | 14.89 | 0.03 | -8.38 | 64 | 17.34 | 2.29 | 305 | 228575 | 14 | 422 | 368 | 0 |
| actors_off | 22.63 | 0.08 | -0.64 | 97 | 25.71 | 2.92 | 650 | 396427 | 14 | 454 | 23 | 0 |
| lod_off | 21.24 | 0.00 | -2.03 | 91 | 24.33 | 2.95 | 648 | 312234 | 17 | 461 | 25 | 0 |
| treelod_off | 22.51 | 0.03 | -0.76 | 97 | 25.58 | 2.92 | 640 | 408326 | 17 | 474 | 33 | 0 |
| grass_off | 23.27 | 0.04 | -0.00 | 100 | 26.40 | 3.00 | 668 | 411140 | 17 | 473 | 5 | 0 |
| water_off | 23.16 | 0.02 | -0.11 | 100 | 26.33 | 3.00 | 669 | 411130 | 17 | 474 | 4 | 0 |
| sky_off | 21.46 | 0.03 | -1.81 | 92 | 24.64 | 3.01 | 672 | 410186 | 17 | 473 | 1 | 0 |
| blended_off | 23.16 | 0.04 | -0.10 | 100 | 26.28 | 2.97 | 662 | 408951 | 15 | 463 | 11 | 0 |
| discard_off | 16.32 | 0.02 | -6.94 | 70 | 19.11 | 2.61 | 482 | 331177 | 13 | 452 | 191 | 0 |
| tex_tiny | 22.51 | 0.07 | -0.76 | 97 | 25.53 | 2.88 | 673 | 411530 | 18 | 5 | 0 | 0 |
| tex_lod_bias | 22.98 | 0.03 | -0.29 | 99 | 26.18 | 3.02 | 673 | 411530 | 18 | 475 | 0 | 0 |
| depth_store | 23.54 | 0.02 | 0.27 | 101 | 26.72 | 3.03 | 673 | 411530 | 18 | 475 | 0 | 32640 |
| baseline_end | 23.23 | 0.04 | -0.04 | 100 | 26.28 | 2.90 | 673 | 411530 | 18 | 475 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.06 ms (5%)
- fragment shading (baseline - flat_frag): 8.41 ms (36%); vertex + raster + HSR floor 14.86 ms
- pixel-proportional work from the 1/4-area viewport: 5.17 ms (22%), rest 18.10 ms
- vertex-bound floor (flat_half_res - clear_only): 13.48 ms
- terrain: +6.10 ms (+26%) [terrain_off]
- full-detail statics: +8.38 ms (+36%) [statics_off]
- actors: +0.64 ms (+3%) [actors_off]
- object LOD: +2.03 ms (+9%) [lod_off]
- tree LOD cards: +0.76 ms (+3%) [treelod_off]
- grass: +0.00 ms (+0%) [grass_off]
- water: +0.11 ms (+0%) [water_off]
- sky + clouds: +1.81 ms (+8%) [sky_off]
- blended (effects): +0.10 ms (+0%) [blended_off]
- all alpha-tested draws: +6.94 ms (+30%) [discard_off]
- discard instruction (vs opaque): +4.79 ms (+21%) [no_discard]
- lighting/fog/grade in lit fragment programs: +3.86 ms (+17%) [unlit_frag]
- normal mapping: +0.91 ms (+4%) [no_normalmap]
- specular: +0.06 ms (+0%) [no_specular]
- terrain layers 2-5: +1.68 ms (+7%) [terrain_1layer]
- texture fetch bandwidth: +0.76 ms (+3%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.29 ms (+1%) [tex_lod_bias]
- run-1 timing method vs clean: 30.31 vs 23.27 ms (+7.04 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.04 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## meadow_grass

Pose [14336, -22528, -3280] yaw 0.0 pitch -8.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 76393/81920 KB, main 25360/32768 KB; textures 515 (no mips 0, in main 47), meshes in main 29.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 24.87 | 0.01 | 0.00 | 100 | 29.01 | 3.98 | 1072 | 423888 | 21 | 408 | 0 | 0 |
| baseline_run1 | 29.21 | 0.07 | 4.34 | 117 | 33.41 | 4.00 | 1072 | 423888 | 21 | 408 | 0 | 0 |
| clear_only | 1.05 | 0.01 | -23.82 | 4 | 2.89 | 1.69 | 0 | 0 | 2 | 0 | 1072 | 0 |
| flat_frag | 15.76 | 0.04 | -9.11 | 63 | 19.40 | 3.50 | 1072 | 423888 | 19 | 0 | 0 | 0 |
| half_res_viewport | 18.89 | 0.02 | -5.98 | 76 | 23.23 | 4.20 | 1072 | 423888 | 21 | 408 | 0 | 0 |
| flat_half_res | 14.62 | 0.04 | -10.25 | 59 | 18.30 | 3.51 | 1072 | 423888 | 19 | 0 | 0 | 0 |
| no_discard | 19.21 | 0.03 | -5.66 | 77 | 23.50 | 4.13 | 1072 | 423888 | 21 | 408 | 0 | 0 |
| unlit_frag | 19.86 | 0.06 | -5.01 | 80 | 23.84 | 3.82 | 1072 | 423888 | 21 | 143 | 0 | 0 |
| no_normalmap | 22.50 | 0.07 | -2.37 | 90 | 26.66 | 4.00 | 1072 | 423888 | 19 | 347 | 0 | 0 |
| no_specular | 24.11 | 0.05 | -0.76 | 97 | 28.39 | 4.13 | 1072 | 423888 | 20 | 408 | 0 | 0 |
| terrain_1layer | 22.59 | 0.08 | -2.28 | 91 | 26.76 | 4.02 | 1072 | 423888 | 21 | 211 | 0 | 0 |
| terrain_off | 21.63 | 0.06 | -3.24 | 87 | 25.60 | 3.78 | 951 | 361936 | 20 | 196 | 121 | 0 |
| statics_off | 13.89 | 0.01 | -10.98 | 56 | 16.49 | 2.44 | 220 | 186521 | 17 | 263 | 852 | 0 |
| actors_off | 24.10 | 0.04 | -0.77 | 97 | 28.30 | 4.07 | 1047 | 404555 | 17 | 386 | 25 | 0 |
| lod_off | 22.57 | 0.06 | -2.30 | 91 | 26.85 | 4.10 | 1047 | 333347 | 20 | 394 | 25 | 0 |
| treelod_off | 24.39 | 0.12 | -0.48 | 98 | 28.64 | 4.09 | 1047 | 420170 | 20 | 407 | 25 | 0 |
| grass_off | 23.36 | 0.14 | -1.51 | 94 | 27.69 | 4.16 | 1060 | 415502 | 20 | 405 | 12 | 0 |
| water_off | 24.80 | 0.03 | -0.07 | 100 | 29.10 | 4.12 | 1066 | 423358 | 19 | 406 | 6 | 0 |
| sky_off | 23.73 | 0.04 | -1.14 | 95 | 28.11 | 4.19 | 1071 | 422544 | 20 | 406 | 1 | 0 |
| blended_off | 24.76 | 0.02 | -0.11 | 100 | 29.04 | 4.15 | 1060 | 421910 | 16 | 391 | 12 | 0 |
| discard_off | 16.81 | 0.03 | -8.06 | 68 | 20.47 | 3.50 | 745 | 317980 | 16 | 361 | 327 | 0 |
| tex_tiny | 23.65 | 0.09 | -1.22 | 95 | 27.95 | 4.11 | 1072 | 423888 | 21 | 5 | 0 | 0 |
| tex_lod_bias | 24.21 | 0.07 | -0.65 | 97 | 28.56 | 4.18 | 1072 | 423888 | 21 | 408 | 0 | 0 |
| depth_store | 25.07 | 0.03 | 0.20 | 101 | 29.41 | 4.16 | 1072 | 423888 | 21 | 408 | 0 | 32640 |
| baseline_end | 24.86 | 0.05 | -0.01 | 100 | 29.04 | 4.04 | 1072 | 423888 | 21 | 408 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (4%)
- fragment shading (baseline - flat_frag): 9.11 ms (37%); vertex + raster + HSR floor 15.76 ms
- pixel-proportional work from the 1/4-area viewport: 7.97 ms (32%), rest 16.90 ms
- vertex-bound floor (flat_half_res - clear_only): 13.57 ms
- terrain: +3.24 ms (+13%) [terrain_off]
- full-detail statics: +10.98 ms (+44%) [statics_off]
- actors: +0.77 ms (+3%) [actors_off]
- object LOD: +2.30 ms (+9%) [lod_off]
- tree LOD cards: +0.48 ms (+2%) [treelod_off]
- grass: +1.51 ms (+6%) [grass_off]
- water: +0.07 ms (+0%) [water_off]
- sky + clouds: +1.14 ms (+5%) [sky_off]
- blended (effects): +0.11 ms (+0%) [blended_off]
- all alpha-tested draws: +8.06 ms (+32%) [discard_off]
- discard instruction (vs opaque): +5.66 ms (+23%) [no_discard]
- lighting/fog/grade in lit fragment programs: +5.01 ms (+20%) [unlit_frag]
- normal mapping: +2.37 ms (+10%) [no_normalmap]
- specular: +0.76 ms (+3%) [no_specular]
- terrain layers 2-5: +2.28 ms (+9%) [terrain_1layer]
- texture fetch bandwidth: +1.22 ms (+5%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.65 ms (+3%) [tex_lod_bias]
- run-1 timing method vs clean: 29.21 vs 24.87 ms (+4.34 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.01 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_overlook

Pose [17500, -53500, 4600] yaw 30.0 pitch -15.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 78627/81920 KB, main 25857/32768 KB; textures 556 (no mips 0, in main 47), meshes in main 32.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 30.45 | 0.02 | 0.00 | 100 | 35.01 | 4.40 | 1218 | 606022 | 21 | 381 | 0 | 0 |
| baseline_run1 | 30.42 | 0.03 | -0.03 | 100 | 35.02 | 4.41 | 1218 | 606022 | 21 | 381 | 0 | 0 |
| clear_only | 1.05 | 0.00 | -29.40 | 3 | 3.07 | 1.87 | 0 | 0 | 2 | 0 | 1218 | 0 |
| flat_frag | 21.28 | 0.00 | -9.17 | 70 | 25.30 | 3.90 | 1218 | 606022 | 21 | 0 | 0 | 0 |
| half_res_viewport | 25.32 | 0.05 | -5.13 | 83 | 30.07 | 4.59 | 1218 | 606022 | 21 | 381 | 0 | 0 |
| flat_half_res | 20.28 | 0.08 | -10.17 | 67 | 24.32 | 3.89 | 1218 | 606022 | 21 | 0 | 0 | 0 |
| no_discard | 24.66 | 0.01 | -5.79 | 81 | 29.38 | 4.56 | 1218 | 606022 | 21 | 381 | 0 | 0 |
| unlit_frag | 25.07 | 0.01 | -5.38 | 82 | 29.45 | 4.23 | 1218 | 606022 | 21 | 126 | 0 | 0 |
| no_normalmap | 27.66 | 0.00 | -2.79 | 91 | 32.21 | 4.40 | 1218 | 606022 | 19 | 334 | 0 | 0 |
| no_specular | 29.61 | 0.01 | -0.84 | 97 | 34.28 | 4.53 | 1218 | 606022 | 20 | 381 | 0 | 0 |
| terrain_1layer | 27.90 | 0.01 | -2.55 | 92 | 32.47 | 4.43 | 1218 | 606022 | 21 | 186 | 0 | 0 |
| terrain_off | 27.02 | 0.01 | -3.43 | 89 | 31.38 | 4.17 | 1091 | 540998 | 20 | 172 | 127 | 0 |
| statics_off | 16.25 | 0.01 | -14.20 | 53 | 19.14 | 2.73 | 279 | 278881 | 17 | 268 | 939 | 0 |
| actors_off | 29.80 | 0.00 | -0.66 | 98 | 34.45 | 4.50 | 1195 | 590919 | 17 | 360 | 23 | 0 |
| lod_off | 25.14 | 0.02 | -5.31 | 83 | 29.85 | 4.54 | 1179 | 416236 | 20 | 355 | 39 | 0 |
| treelod_off | 28.72 | 0.04 | -1.73 | 94 | 33.32 | 4.44 | 1151 | 600940 | 20 | 380 | 67 | 0 |
| grass_off | 30.40 | 0.05 | -0.05 | 100 | 35.13 | 4.59 | 1216 | 605968 | 20 | 379 | 2 | 0 |
| water_off | 30.24 | 0.06 | -0.21 | 99 | 34.96 | 4.56 | 1204 | 605112 | 19 | 379 | 14 | 0 |
| sky_off | 29.75 | 0.04 | -0.70 | 98 | 34.52 | 4.60 | 1217 | 604678 | 20 | 379 | 1 | 0 |
| blended_off | 30.22 | 0.04 | -0.23 | 99 | 34.90 | 4.55 | 1206 | 603342 | 17 | 367 | 12 | 0 |
| discard_off | 20.94 | 0.02 | -9.51 | 69 | 24.74 | 3.65 | 744 | 467002 | 15 | 339 | 474 | 0 |
| tex_tiny | 29.07 | 0.02 | -1.38 | 95 | 33.76 | 4.54 | 1218 | 606022 | 21 | 5 | 0 | 0 |
| tex_lod_bias | 29.32 | 0.01 | -1.13 | 96 | 34.06 | 4.59 | 1218 | 606022 | 21 | 381 | 0 | 0 |
| depth_store | 30.69 | 0.02 | 0.24 | 101 | 35.42 | 4.60 | 1218 | 606022 | 21 | 381 | 0 | 32640 |
| baseline_end | 30.46 | 0.00 | 0.01 | 100 | 35.03 | 4.41 | 1218 | 606022 | 21 | 381 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (3%)
- fragment shading (baseline - flat_frag): 9.17 ms (30%); vertex + raster + HSR floor 21.28 ms
- pixel-proportional work from the 1/4-area viewport: 6.84 ms (22%), rest 23.61 ms
- vertex-bound floor (flat_half_res - clear_only): 19.23 ms
- terrain: +3.43 ms (+11%) [terrain_off]
- full-detail statics: +14.20 ms (+47%) [statics_off]
- actors: +0.66 ms (+2%) [actors_off]
- object LOD: +5.31 ms (+17%) [lod_off]
- tree LOD cards: +1.73 ms (+6%) [treelod_off]
- grass: +0.05 ms (+0%) [grass_off]
- water: +0.21 ms (+1%) [water_off]
- sky + clouds: +0.70 ms (+2%) [sky_off]
- blended (effects): +0.23 ms (+1%) [blended_off]
- all alpha-tested draws: +9.51 ms (+31%) [discard_off]
- discard instruction (vs opaque): +5.79 ms (+19%) [no_discard]
- lighting/fog/grade in lit fragment programs: +5.38 ms (+18%) [unlit_frag]
- normal mapping: +2.79 ms (+9%) [no_normalmap]
- specular: +0.84 ms (+3%) [no_specular]
- terrain layers 2-5: +2.55 ms (+8%) [terrain_1layer]
- texture fetch bandwidth: +1.38 ms (+5%) [tex_tiny]
- fine mips (coarse LOD bias saves): +1.13 ms (+4%) [tex_lod_bias]
- run-1 timing method vs clean: 30.42 vs 30.45 ms (-0.03 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.01 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## Summary

| pose | baseline ms | floor ms | fragment ms | pixel-proportional ms |
|---|---:|---:|---:|---:|
| riverwood_bridge | 68.19 | 1.05 | 10.06 | 19.81 |
| whiterun_vista | 23.27 | 1.06 | 8.41 | 5.17 |
| meadow_grass | 24.87 | 1.05 | 9.11 | 7.97 |
| riverwood_overlook | 30.45 | 1.05 | 9.17 | 6.84 |
