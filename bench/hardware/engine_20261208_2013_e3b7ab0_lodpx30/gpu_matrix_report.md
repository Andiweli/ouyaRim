# GPU attribution matrix

Label: **HARDWARE**; build e3b7ab0; 320 rows.

Samples per row 16, warm-up 6 frames, passes 2, run time 258.1 s.

GPU time = sampled frame, sceGxmEndScene -> fragment done, median per row, then median over passes (`clean` timing: vblank 0, display queue drained, GPU idle at scene start). Scene = sceGxmBeginScene -> done (includes vertex work overlapped with CPU submission). Spread = max - min over passes.


## riverwood_bridge

Pose [21600, -45600, -3] yaw 20.0 pitch 0.0 hour 12.0, settled at frame 264. GPU memory: CDRAM 70739/81920 KB, main 8312/32768 KB; textures 448 (no mips 0, in main 0), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 27.16 | 0.04 | 0.00 | 100 | 34.01 | 6.68 | 1167 | 471215 | 38 | 651 | 0 | 0 |
| baseline_run1 | 27.14 | 0.02 | -0.01 | 100 | 34.10 | 6.77 | 1167 | 471215 | 38 | 651 | 0 | 0 |
| clear_only | 1.05 | 0.00 | -26.10 | 4 | 4.90 | 3.68 | 0 | 0 | 2 | 0 | 1167 | 0 |
| flat_frag | 17.79 | 0.03 | -9.37 | 65 | 23.67 | 5.74 | 1167 | 471215 | 34 | 0 | 0 | 0 |
| half_res_viewport | 21.05 | 0.02 | -6.10 | 78 | 27.97 | 6.76 | 1167 | 471215 | 38 | 651 | 0 | 0 |
| flat_half_res | 16.33 | 0.03 | -10.82 | 60 | 22.27 | 5.79 | 1167 | 471215 | 34 | 0 | 0 | 0 |
| no_discard | 20.52 | 0.02 | -6.64 | 76 | 27.43 | 6.76 | 1167 | 471215 | 38 | 651 | 0 | 0 |
| unlit_frag | 21.26 | 0.02 | -5.90 | 78 | 27.71 | 6.28 | 1167 | 471215 | 38 | 209 | 0 | 0 |
| no_normalmap | 22.20 | 0.06 | -4.95 | 82 | 28.96 | 6.56 | 1167 | 471215 | 37 | 579 | 0 | 0 |
| no_specular | 26.12 | 0.03 | -1.04 | 96 | 33.00 | 6.71 | 1167 | 471215 | 37 | 651 | 0 | 0 |
| terrain_1layer | 26.78 | 0.04 | -0.37 | 99 | 33.44 | 6.49 | 1167 | 471215 | 38 | 293 | 0 | 0 |
| terrain_off | 25.05 | 0.03 | -2.11 | 92 | 31.31 | 6.07 | 969 | 369839 | 37 | 270 | 198 | 0 |
| statics_off | 16.33 | 0.02 | -10.82 | 60 | 21.48 | 4.98 | 361 | 303421 | 22 | 495 | 806 | 0 |
| occlusion_off | 27.08 | 0.02 | -0.07 | 100 | 34.04 | 6.76 | 1167 | 471215 | 38 | 651 | 0 | 0 |
| actors_off | 25.59 | 0.06 | -1.56 | 94 | 32.42 | 6.65 | 1122 | 442384 | 33 | 614 | 45 | 0 |
| lod_off | 22.95 | 0.04 | -4.20 | 85 | 29.79 | 6.69 | 1134 | 315460 | 37 | 627 | 33 | 0 |
| treelod_off | 26.93 | 0.05 | -0.23 | 99 | 33.82 | 6.70 | 1144 | 468397 | 37 | 650 | 23 | 0 |
| grass_off | 27.12 | 0.01 | -0.04 | 100 | 34.03 | 6.77 | 1167 | 471215 | 38 | 651 | 0 | 0 |
| water_off | 26.99 | 0.01 | -0.17 | 99 | 33.87 | 6.72 | 1152 | 469633 | 37 | 650 | 15 | 0 |
| sky_off | 26.58 | 0.01 | -0.58 | 98 | 33.52 | 6.76 | 1166 | 469871 | 37 | 649 | 1 | 0 |
| blended_off | 26.29 | 0.03 | -0.86 | 97 | 32.99 | 6.53 | 1103 | 455393 | 18 | 565 | 64 | 0 |
| discard_off | 18.25 | 0.01 | -8.90 | 67 | 24.29 | 5.89 | 772 | 383251 | 32 | 606 | 395 | 0 |
| tex_tiny | 26.34 | 0.01 | -0.82 | 97 | 33.16 | 6.67 | 1167 | 471215 | 38 | 5 | 0 | 0 |
| tex_lod_bias | 26.90 | 0.02 | -0.26 | 99 | 33.84 | 6.78 | 1167 | 471215 | 38 | 651 | 0 | 0 |
| depth_store | 27.33 | 0.03 | 0.18 | 101 | 34.29 | 6.79 | 1167 | 471215 | 38 | 651 | 0 | 32640 |
| no_point_lights | 25.49 | 0.05 | -1.67 | 94 | 31.91 | 6.24 | 1167 | 471215 | 35 | 640 | 0 | 0 |
| no_point_lights_unlit | 20.69 | 0.02 | -6.46 | 76 | 26.59 | 5.73 | 1167 | 471215 | 35 | 202 | 0 | 0 |
| flat_no_blend | 17.08 | 0.01 | -10.07 | 63 | 22.82 | 5.58 | 1103 | 455393 | 18 | 0 | 64 | 0 |
| pl_framewide | 32.83 | 0.01 | 5.67 | 121 | 39.36 | 6.35 | 1167 | 471215 | 34 | 636 | 0 | 0 |
| terrain_rowmajor | 27.77 | 0.05 | 0.61 | 102 | 34.77 | 6.82 | 1167 | 471215 | 38 | 651 | 0 | 0 |
| mesh_lod_off | 30.61 | 0.04 | 3.45 | 113 | 36.49 | 5.70 | 1168 | 610501 | 38 | 651 | 0 | 0 |
| baseline_end | 27.16 | 0.01 | 0.00 | 100 | 34.03 | 6.67 | 1167 | 471215 | 38 | 651 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (4%)
- fragment shading (baseline - flat_frag): 9.37 ms (35%); vertex + raster + HSR floor 17.79 ms
- pixel-proportional work from the 1/4-area viewport: 8.14 ms (30%), rest 19.02 ms
- vertex-bound floor (flat_half_res - clear_only): 15.28 ms
- terrain: +2.11 ms (+8%) [terrain_off]
- full-detail statics: +10.82 ms (+40%) [statics_off]
- actors: +1.56 ms (+6%) [actors_off]
- object LOD: +4.20 ms (+15%) [lod_off]
- tree LOD cards: +0.23 ms (+1%) [treelod_off]
- grass: +0.04 ms (+0%) [grass_off]
- water: +0.17 ms (+1%) [water_off]
- sky + clouds: +0.58 ms (+2%) [sky_off]
- blended (effects): +0.86 ms (+3%) [blended_off]
- all alpha-tested draws: +8.90 ms (+33%) [discard_off]
- discard instruction (vs opaque): +6.64 ms (+24%) [no_discard]
- lighting/fog/grade in lit fragment programs: +5.90 ms (+22%) [unlit_frag]
- normal mapping: +4.95 ms (+18%) [no_normalmap]
- specular: +1.04 ms (+4%) [no_specular]
- terrain layers 2-5: +0.37 ms (+1%) [terrain_1layer]
- texture fetch bandwidth: +0.82 ms (+3%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.26 ms (+1%) [tex_lod_bias]
- point lights (T-P3): +1.67 ms (+6%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +6.46 ms (+24%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +10.07 ms (+37%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +5.67 ms saved (+21%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.61 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +3.45 ms saved (+13%) [mesh_lod_off]
- run-1 timing method vs clean: 27.14 vs 27.16 ms (-0.01 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.00 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## whiterun_vista

Pose [24500, -30500, 1600] yaw -15.0 pitch -6.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 79966/81920 KB, main 8312/32768 KB; textures 500 (no mips 0, in main 0), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 21.63 | 0.05 | 0.00 | 100 | 25.39 | 3.59 | 668 | 362807 | 18 | 472 | 0 | 0 |
| baseline_run1 | 29.68 | 0.07 | 8.05 | 137 | 33.41 | 3.57 | 668 | 362807 | 18 | 472 | 0 | 0 |
| clear_only | 1.05 | 0.01 | -20.58 | 5 | 3.06 | 1.86 | 0 | 0 | 2 | 0 | 668 | 0 |
| flat_frag | 13.05 | 0.02 | -8.58 | 60 | 16.20 | 3.00 | 668 | 362807 | 18 | 0 | 0 | 0 |
| half_res_viewport | 17.75 | 0.05 | -3.88 | 82 | 21.55 | 3.65 | 668 | 362807 | 18 | 472 | 0 | 0 |
| flat_half_res | 12.80 | 0.03 | -8.83 | 59 | 15.98 | 3.01 | 668 | 362807 | 18 | 0 | 0 | 0 |
| no_discard | 16.49 | 0.00 | -5.14 | 76 | 20.25 | 3.61 | 668 | 362807 | 18 | 472 | 0 | 0 |
| unlit_frag | 17.97 | 0.02 | -3.66 | 83 | 21.42 | 3.28 | 668 | 362807 | 18 | 88 | 0 | 0 |
| no_normalmap | 20.93 | 0.03 | -0.70 | 97 | 24.69 | 3.58 | 668 | 362807 | 16 | 446 | 0 | 0 |
| no_specular | 21.55 | 0.03 | -0.08 | 100 | 25.35 | 3.64 | 668 | 362807 | 17 | 472 | 0 | 0 |
| terrain_1layer | 20.03 | 0.06 | -1.60 | 93 | 23.53 | 3.34 | 668 | 362807 | 18 | 123 | 0 | 0 |
| terrain_off | 16.30 | 0.05 | -5.33 | 75 | 19.38 | 2.92 | 458 | 255287 | 17 | 100 | 210 | 0 |
| statics_off | 14.87 | 0.03 | -6.76 | 69 | 17.91 | 2.89 | 300 | 247565 | 14 | 419 | 368 | 0 |
| occlusion_off | 21.59 | 0.05 | -0.04 | 100 | 25.34 | 3.60 | 668 | 362807 | 18 | 472 | 0 | 0 |
| actors_off | 21.00 | 0.03 | -0.63 | 97 | 24.70 | 3.55 | 645 | 347704 | 14 | 451 | 23 | 0 |
| lod_off | 18.95 | 0.02 | -2.68 | 88 | 22.70 | 3.58 | 648 | 244054 | 17 | 454 | 20 | 0 |
| treelod_off | 20.83 | 0.02 | -0.80 | 96 | 24.56 | 3.56 | 635 | 359603 | 17 | 471 | 33 | 0 |
| grass_off | 21.57 | 0.04 | -0.06 | 100 | 25.35 | 3.63 | 663 | 362417 | 17 | 470 | 5 | 0 |
| water_off | 21.62 | 0.05 | -0.01 | 100 | 25.40 | 3.63 | 663 | 362313 | 17 | 471 | 5 | 0 |
| sky_off | 19.50 | 0.02 | -2.13 | 90 | 23.30 | 3.64 | 667 | 361463 | 17 | 470 | 1 | 0 |
| blended_off | 21.46 | 0.01 | -0.17 | 99 | 25.22 | 3.60 | 658 | 360789 | 15 | 460 | 10 | 0 |
| discard_off | 15.27 | 0.03 | -6.36 | 71 | 18.65 | 3.23 | 477 | 304558 | 13 | 449 | 191 | 0 |
| tex_tiny | 20.85 | 0.05 | -0.78 | 96 | 24.52 | 3.52 | 668 | 362807 | 18 | 5 | 0 | 0 |
| tex_lod_bias | 21.22 | 0.05 | -0.41 | 98 | 25.03 | 3.65 | 668 | 362807 | 18 | 472 | 0 | 0 |
| depth_store | 21.78 | 0.05 | 0.15 | 101 | 25.59 | 3.65 | 668 | 362807 | 18 | 472 | 0 | 32640 |
| no_point_lights | 21.57 | 0.05 | -0.05 | 100 | 25.43 | 3.66 | 668 | 362807 | 18 | 472 | 0 | 0 |
| no_point_lights_unlit | 18.02 | 0.00 | -3.60 | 83 | 21.52 | 3.31 | 668 | 362807 | 18 | 88 | 0 | 0 |
| flat_no_blend | 12.96 | 0.03 | -8.67 | 60 | 16.12 | 3.01 | 658 | 360789 | 15 | 0 | 10 | 0 |
| pl_framewide | 21.59 | 0.01 | -0.04 | 100 | 25.47 | 3.73 | 668 | 362807 | 18 | 472 | 0 | 0 |
| terrain_rowmajor | 22.25 | 0.03 | 0.62 | 103 | 26.09 | 3.66 | 668 | 362807 | 18 | 472 | 0 | 0 |
| mesh_lod_off | 23.11 | 0.06 | 1.48 | 107 | 26.39 | 3.10 | 668 | 430520 | 18 | 472 | 0 | 0 |
| baseline_end | 21.62 | 0.07 | -0.01 | 100 | 25.38 | 3.59 | 668 | 362807 | 18 | 472 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (5%)
- fragment shading (baseline - flat_frag): 8.58 ms (40%); vertex + raster + HSR floor 13.05 ms
- pixel-proportional work from the 1/4-area viewport: 5.17 ms (24%), rest 16.46 ms
- vertex-bound floor (flat_half_res - clear_only): 11.74 ms
- terrain: +5.33 ms (+25%) [terrain_off]
- full-detail statics: +6.76 ms (+31%) [statics_off]
- actors: +0.63 ms (+3%) [actors_off]
- object LOD: +2.68 ms (+12%) [lod_off]
- tree LOD cards: +0.80 ms (+4%) [treelod_off]
- grass: +0.06 ms (+0%) [grass_off]
- water: +0.01 ms (+0%) [water_off]
- sky + clouds: +2.13 ms (+10%) [sky_off]
- blended (effects): +0.17 ms (+1%) [blended_off]
- all alpha-tested draws: +6.36 ms (+29%) [discard_off]
- discard instruction (vs opaque): +5.14 ms (+24%) [no_discard]
- lighting/fog/grade in lit fragment programs: +3.66 ms (+17%) [unlit_frag]
- normal mapping: +0.70 ms (+3%) [no_normalmap]
- specular: +0.08 ms (+0%) [no_specular]
- terrain layers 2-5: +1.60 ms (+7%) [terrain_1layer]
- texture fetch bandwidth: +0.78 ms (+4%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.41 ms (+2%) [tex_lod_bias]
- point lights (T-P3): +0.05 ms (+0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +3.60 ms (+17%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +8.67 ms (+40%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): -0.04 ms saved (-0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.62 ms saved (+3%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +1.48 ms saved (+7%) [mesh_lod_off]
- run-1 timing method vs clean: 29.68 vs 21.63 ms (+8.05 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.01 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## meadow_grass

Pose [14336, -22528, -3280] yaw 0.0 pitch -8.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 81809/81920 KB, main 17608/32768 KB; textures 604 (no mips 0, in main 67), meshes in main 40.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 21.13 | 0.04 | 0.00 | 100 | 26.70 | 5.42 | 1060 | 285034 | 22 | 418 | 0 | 0 |
| baseline_run1 | 27.82 | 0.01 | 6.69 | 132 | 33.41 | 5.40 | 1060 | 285034 | 22 | 418 | 0 | 0 |
| clear_only | 1.06 | 0.00 | -20.07 | 5 | 4.13 | 2.92 | 0 | 0 | 2 | 0 | 1060 | 0 |
| flat_frag | 12.09 | 0.01 | -9.03 | 57 | 16.92 | 4.68 | 1060 | 285034 | 20 | 0 | 0 | 0 |
| half_res_viewport | 15.67 | 0.04 | -5.46 | 74 | 21.41 | 5.52 | 1060 | 285034 | 22 | 418 | 0 | 0 |
| flat_half_res | 11.39 | 0.01 | -9.74 | 54 | 16.23 | 4.68 | 1060 | 285034 | 20 | 0 | 0 | 0 |
| no_discard | 15.60 | 0.07 | -5.53 | 74 | 21.17 | 5.41 | 1060 | 285034 | 22 | 418 | 0 | 0 |
| unlit_frag | 16.66 | 0.05 | -4.47 | 79 | 21.92 | 5.11 | 1060 | 285034 | 22 | 144 | 0 | 0 |
| no_normalmap | 19.60 | 0.04 | -1.52 | 93 | 25.07 | 5.31 | 1060 | 285034 | 20 | 357 | 0 | 0 |
| no_specular | 20.61 | 0.01 | -0.52 | 98 | 26.21 | 5.44 | 1060 | 285034 | 21 | 418 | 0 | 0 |
| terrain_1layer | 18.90 | 0.04 | -2.22 | 89 | 24.41 | 5.33 | 1060 | 285034 | 22 | 214 | 0 | 0 |
| terrain_off | 18.30 | 0.02 | -2.82 | 87 | 23.50 | 5.07 | 939 | 223082 | 21 | 198 | 121 | 0 |
| statics_off | 13.84 | 0.03 | -7.29 | 65 | 17.66 | 3.66 | 212 | 188842 | 18 | 274 | 848 | 0 |
| occlusion_off | 21.15 | 0.01 | 0.02 | 100 | 26.68 | 5.39 | 1060 | 285034 | 22 | 418 | 0 | 0 |
| actors_off | 20.48 | 0.04 | -0.65 | 97 | 26.06 | 5.40 | 1035 | 265701 | 18 | 396 | 25 | 0 |
| lod_off | 18.60 | 0.03 | -2.53 | 88 | 24.18 | 5.44 | 1044 | 192266 | 21 | 400 | 16 | 0 |
| treelod_off | 20.59 | 0.05 | -0.53 | 97 | 26.19 | 5.43 | 1035 | 281316 | 21 | 417 | 25 | 0 |
| grass_off | 19.61 | 0.07 | -1.51 | 93 | 25.28 | 5.48 | 1048 | 276648 | 21 | 415 | 12 | 0 |
| water_off | 21.09 | 0.07 | -0.04 | 100 | 26.75 | 5.50 | 1053 | 284410 | 19 | 417 | 7 | 0 |
| sky_off | 19.77 | 0.05 | -1.36 | 94 | 25.47 | 5.53 | 1059 | 283690 | 21 | 416 | 1 | 0 |
| blended_off | 21.04 | 0.01 | -0.08 | 100 | 26.74 | 5.50 | 1048 | 283056 | 17 | 401 | 12 | 0 |
| discard_off | 14.52 | 0.01 | -6.60 | 69 | 19.47 | 4.81 | 736 | 233706 | 17 | 372 | 324 | 0 |
| tex_tiny | 19.97 | 0.02 | -1.16 | 95 | 25.60 | 5.48 | 1060 | 285034 | 22 | 5 | 0 | 0 |
| tex_lod_bias | 20.59 | 0.01 | -0.54 | 97 | 26.35 | 5.59 | 1060 | 285034 | 22 | 418 | 0 | 0 |
| depth_store | 21.35 | 0.04 | 0.23 | 101 | 27.05 | 5.51 | 1060 | 285034 | 22 | 418 | 0 | 32640 |
| no_point_lights | 21.15 | 0.07 | 0.03 | 100 | 26.85 | 5.51 | 1060 | 285034 | 22 | 418 | 0 | 0 |
| no_point_lights_unlit | 16.61 | 0.07 | -4.51 | 79 | 21.92 | 5.11 | 1060 | 285034 | 22 | 144 | 0 | 0 |
| flat_no_blend | 12.03 | 0.02 | -9.09 | 57 | 16.85 | 4.66 | 1048 | 283056 | 17 | 0 | 12 | 0 |
| pl_framewide | 21.16 | 0.01 | 0.04 | 100 | 26.83 | 5.51 | 1060 | 285034 | 22 | 418 | 0 | 0 |
| terrain_rowmajor | 21.52 | 0.05 | 0.40 | 102 | 27.19 | 5.49 | 1060 | 285034 | 22 | 418 | 0 | 0 |
| mesh_lod_off | 24.32 | 0.05 | 3.20 | 115 | 28.88 | 4.39 | 1064 | 426209 | 22 | 419 | 0 | 0 |
| baseline_end | 21.19 | 0.04 | 0.07 | 100 | 26.78 | 5.42 | 1060 | 285034 | 22 | 418 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.06 ms (5%)
- fragment shading (baseline - flat_frag): 9.03 ms (43%); vertex + raster + HSR floor 12.09 ms
- pixel-proportional work from the 1/4-area viewport: 7.27 ms (34%), rest 13.85 ms
- vertex-bound floor (flat_half_res - clear_only): 10.33 ms
- terrain: +2.82 ms (+13%) [terrain_off]
- full-detail statics: +7.29 ms (+35%) [statics_off]
- actors: +0.65 ms (+3%) [actors_off]
- object LOD: +2.53 ms (+12%) [lod_off]
- tree LOD cards: +0.53 ms (+3%) [treelod_off]
- grass: +1.51 ms (+7%) [grass_off]
- water: +0.04 ms (+0%) [water_off]
- sky + clouds: +1.36 ms (+6%) [sky_off]
- blended (effects): +0.08 ms (+0%) [blended_off]
- all alpha-tested draws: +6.60 ms (+31%) [discard_off]
- discard instruction (vs opaque): +5.53 ms (+26%) [no_discard]
- lighting/fog/grade in lit fragment programs: +4.47 ms (+21%) [unlit_frag]
- normal mapping: +1.52 ms (+7%) [no_normalmap]
- specular: +0.52 ms (+2%) [no_specular]
- terrain layers 2-5: +2.22 ms (+11%) [terrain_1layer]
- texture fetch bandwidth: +1.16 ms (+5%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.54 ms (+3%) [tex_lod_bias]
- point lights (T-P3): -0.03 ms (-0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +4.51 ms (+21%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +9.09 ms (+43%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.04 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.40 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +3.20 ms saved (+15%) [mesh_lod_off]
- run-1 timing method vs clean: 27.82 vs 21.13 ms (+6.69 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.07 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_overlook

Pose [17500, -53500, 4600] yaw 30.0 pitch -15.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 81600/81920 KB, main 19150/32768 KB; textures 612 (no mips 0, in main 69), meshes in main 47.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 24.39 | 0.03 | 0.00 | 100 | 30.75 | 6.21 | 1201 | 391582 | 21 | 371 | 0 | 0 |
| baseline_run1 | 26.89 | 0.12 | 2.51 | 110 | 33.34 | 6.27 | 1201 | 391582 | 21 | 371 | 0 | 0 |
| clear_only | 1.05 | 0.01 | -23.33 | 4 | 4.67 | 3.46 | 0 | 0 | 2 | 0 | 1201 | 0 |
| flat_frag | 15.58 | 0.02 | -8.81 | 64 | 21.19 | 5.47 | 1201 | 391582 | 21 | 0 | 0 | 0 |
| half_res_viewport | 20.25 | 0.08 | -4.13 | 83 | 26.75 | 6.30 | 1201 | 391582 | 21 | 371 | 0 | 0 |
| flat_half_res | 15.10 | 0.07 | -9.28 | 62 | 20.78 | 5.48 | 1201 | 391582 | 21 | 0 | 0 | 0 |
| no_discard | 18.97 | 0.01 | -5.41 | 78 | 25.34 | 6.22 | 1201 | 391582 | 21 | 371 | 0 | 0 |
| unlit_frag | 19.31 | 0.01 | -5.08 | 79 | 25.41 | 5.94 | 1201 | 391582 | 21 | 128 | 0 | 0 |
| no_normalmap | 22.47 | 0.01 | -1.91 | 92 | 28.82 | 6.19 | 1201 | 391582 | 19 | 324 | 0 | 0 |
| no_specular | 23.74 | 0.03 | -0.64 | 97 | 30.19 | 6.27 | 1201 | 391582 | 20 | 371 | 0 | 0 |
| terrain_1layer | 21.97 | 0.02 | -2.41 | 90 | 28.29 | 6.17 | 1201 | 391582 | 21 | 187 | 0 | 0 |
| terrain_off | 21.50 | 0.02 | -2.89 | 88 | 27.57 | 5.91 | 1074 | 326558 | 20 | 169 | 127 | 0 |
| statics_off | 14.35 | 0.04 | -10.03 | 59 | 18.87 | 4.37 | 264 | 244075 | 17 | 258 | 937 | 0 |
| occlusion_off | 24.41 | 0.01 | 0.02 | 100 | 30.82 | 6.25 | 1201 | 391582 | 21 | 371 | 0 | 0 |
| actors_off | 23.80 | 0.07 | -0.59 | 98 | 30.21 | 6.27 | 1178 | 376479 | 17 | 350 | 23 | 0 |
| lod_off | 20.47 | 0.05 | -3.91 | 84 | 26.86 | 6.23 | 1176 | 236786 | 20 | 347 | 25 | 0 |
| treelod_off | 22.87 | 0.01 | -1.52 | 94 | 29.24 | 6.19 | 1134 | 386500 | 20 | 370 | 67 | 0 |
| grass_off | 24.38 | 0.02 | -0.01 | 100 | 30.84 | 6.32 | 1199 | 391528 | 20 | 369 | 2 | 0 |
| water_off | 24.21 | 0.06 | -0.18 | 99 | 30.64 | 6.28 | 1188 | 390488 | 19 | 370 | 13 | 0 |
| sky_off | 23.65 | 0.05 | -0.73 | 97 | 30.11 | 6.29 | 1200 | 390238 | 20 | 369 | 1 | 0 |
| blended_off | 24.15 | 0.01 | -0.24 | 99 | 30.58 | 6.26 | 1189 | 388902 | 17 | 357 | 12 | 0 |
| discard_off | 16.63 | 0.01 | -7.75 | 68 | 22.11 | 5.31 | 729 | 315858 | 15 | 329 | 472 | 0 |
| tex_tiny | 23.21 | 0.07 | -1.18 | 95 | 29.65 | 6.29 | 1201 | 391582 | 21 | 5 | 0 | 0 |
| tex_lod_bias | 23.48 | 0.00 | -0.91 | 96 | 29.99 | 6.35 | 1201 | 391582 | 21 | 371 | 0 | 0 |
| depth_store | 24.59 | 0.04 | 0.21 | 101 | 31.07 | 6.33 | 1201 | 391582 | 21 | 371 | 0 | 32640 |
| no_point_lights | 24.37 | 0.04 | -0.02 | 100 | 30.84 | 6.31 | 1201 | 391582 | 21 | 371 | 0 | 0 |
| no_point_lights_unlit | 19.31 | 0.01 | -5.07 | 79 | 25.43 | 5.95 | 1201 | 391582 | 21 | 128 | 0 | 0 |
| flat_no_blend | 15.42 | 0.01 | -8.97 | 63 | 21.00 | 5.44 | 1189 | 388902 | 17 | 0 | 12 | 0 |
| pl_framewide | 24.38 | 0.02 | -0.01 | 100 | 30.84 | 6.32 | 1201 | 391582 | 21 | 371 | 0 | 0 |
| terrain_rowmajor | 24.82 | 0.01 | 0.43 | 102 | 31.29 | 6.32 | 1201 | 391582 | 21 | 371 | 0 | 0 |
| mesh_lod_off | 28.82 | 0.03 | 4.43 | 118 | 33.80 | 4.83 | 1203 | 571216 | 21 | 371 | 0 | 0 |
| baseline_end | 24.39 | 0.04 | 0.00 | 100 | 30.75 | 6.22 | 1201 | 391582 | 21 | 371 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (4%)
- fragment shading (baseline - flat_frag): 8.81 ms (36%); vertex + raster + HSR floor 15.58 ms
- pixel-proportional work from the 1/4-area viewport: 5.51 ms (23%), rest 18.87 ms
- vertex-bound floor (flat_half_res - clear_only): 14.05 ms
- terrain: +2.89 ms (+12%) [terrain_off]
- full-detail statics: +10.03 ms (+41%) [statics_off]
- actors: +0.59 ms (+2%) [actors_off]
- object LOD: +3.91 ms (+16%) [lod_off]
- tree LOD cards: +1.52 ms (+6%) [treelod_off]
- grass: +0.01 ms (+0%) [grass_off]
- water: +0.18 ms (+1%) [water_off]
- sky + clouds: +0.73 ms (+3%) [sky_off]
- blended (effects): +0.24 ms (+1%) [blended_off]
- all alpha-tested draws: +7.75 ms (+32%) [discard_off]
- discard instruction (vs opaque): +5.41 ms (+22%) [no_discard]
- lighting/fog/grade in lit fragment programs: +5.08 ms (+21%) [unlit_frag]
- normal mapping: +1.91 ms (+8%) [no_normalmap]
- specular: +0.64 ms (+3%) [no_specular]
- terrain layers 2-5: +2.41 ms (+10%) [terrain_1layer]
- texture fetch bandwidth: +1.18 ms (+5%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.91 ms (+4%) [tex_lod_bias]
- point lights (T-P3): +0.02 ms (+0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +5.07 ms (+21%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +8.97 ms (+37%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): -0.01 ms saved (-0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.43 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +4.43 ms saved (+18%) [mesh_lod_off]
- run-1 timing method vs clean: 26.89 vs 24.39 ms (+2.51 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.00 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_inn

Pose [-285, -168, 118] yaw -60.0 pitch -5.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 79875/81920 KB, main 23730/32768 KB; textures 714 (no mips 0, in main 90), meshes in main 62.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 16.47 | 0.03 | 0.00 | 100 | 19.28 | 2.65 | 438 | 92893 | 26 | 215 | 0 | 0 |
| baseline_run1 | 30.56 | 0.04 | 14.10 | 186 | 33.34 | 2.63 | 438 | 92893 | 26 | 215 | 0 | 0 |
| clear_only | 1.05 | 0.01 | -15.41 | 6 | 2.67 | 1.47 | 0 | 0 | 2 | 0 | 438 | 0 |
| flat_frag | 7.07 | 0.01 | -9.40 | 43 | 9.58 | 2.36 | 438 | 92893 | 26 | 0 | 0 | 0 |
| half_res_viewport | 10.81 | 0.01 | -5.65 | 66 | 13.65 | 2.69 | 438 | 92893 | 26 | 215 | 0 | 0 |
| flat_half_res | 6.62 | 0.01 | -9.84 | 40 | 9.16 | 2.39 | 438 | 92893 | 26 | 0 | 0 | 0 |
| no_discard | 13.60 | 0.00 | -2.87 | 83 | 16.44 | 2.67 | 438 | 92893 | 26 | 215 | 0 | 0 |
| unlit_frag | 8.42 | 0.00 | -8.04 | 51 | 11.14 | 2.58 | 438 | 92893 | 26 | 125 | 0 | 0 |
| no_normalmap | 8.72 | 0.00 | -7.75 | 53 | 11.48 | 2.61 | 438 | 92893 | 25 | 125 | 0 | 0 |
| no_specular | 16.33 | 0.00 | -0.13 | 99 | 19.17 | 2.69 | 438 | 92893 | 25 | 215 | 0 | 0 |
| terrain_1layer | 16.46 | 0.04 | -0.00 | 100 | 19.37 | 2.76 | 438 | 92893 | 26 | 215 | 0 | 0 |
| terrain_off | 16.46 | 0.01 | -0.01 | 100 | 19.31 | 2.68 | 438 | 92893 | 26 | 215 | 0 | 0 |
| statics_off | 6.00 | 0.01 | -10.47 | 36 | 7.93 | 1.78 | 77 | 34344 | 18 | 59 | 361 | 0 |
| occlusion_off | 16.46 | 0.00 | -0.00 | 100 | 19.25 | 2.64 | 438 | 92893 | 26 | 215 | 0 | 0 |
| actors_off | 15.09 | 0.03 | -1.38 | 92 | 17.71 | 2.46 | 378 | 59781 | 20 | 170 | 60 | 0 |
| lod_off | 16.45 | 0.02 | -0.02 | 100 | 19.29 | 2.69 | 438 | 92893 | 26 | 215 | 0 | 0 |
| treelod_off | 16.45 | 0.03 | -0.01 | 100 | 19.29 | 2.69 | 438 | 92893 | 26 | 215 | 0 | 0 |
| grass_off | 16.44 | 0.03 | -0.02 | 100 | 19.29 | 2.69 | 438 | 92893 | 26 | 215 | 0 | 0 |
| water_off | 16.45 | 0.02 | -0.02 | 100 | 19.31 | 2.69 | 438 | 92893 | 26 | 215 | 0 | 0 |
| sky_off | 16.46 | 0.02 | -0.01 | 100 | 19.31 | 2.71 | 438 | 92893 | 26 | 215 | 0 | 0 |
| blended_off | 15.36 | 0.00 | -1.10 | 93 | 18.06 | 2.55 | 401 | 87797 | 12 | 177 | 37 | 0 |
| discard_off | 15.03 | 0.01 | -1.44 | 91 | 17.73 | 2.55 | 393 | 81205 | 21 | 198 | 45 | 0 |
| tex_tiny | 16.07 | 0.01 | -0.40 | 98 | 18.86 | 2.66 | 438 | 92893 | 26 | 2 | 0 | 0 |
| tex_lod_bias | 16.41 | 0.02 | -0.05 | 100 | 19.26 | 2.69 | 438 | 92893 | 26 | 215 | 0 | 0 |
| depth_store | 16.63 | 0.03 | 0.16 | 101 | 19.47 | 2.69 | 438 | 92893 | 26 | 215 | 0 | 32640 |
| no_point_lights | 11.75 | 0.00 | -4.71 | 71 | 14.35 | 2.43 | 438 | 92893 | 24 | 185 | 0 | 0 |
| no_point_lights_unlit | 6.93 | 0.01 | -9.54 | 42 | 9.35 | 2.27 | 438 | 92893 | 24 | 109 | 0 | 0 |
| flat_no_blend | 6.55 | 0.04 | -9.92 | 40 | 8.96 | 2.26 | 401 | 87797 | 12 | 0 | 37 | 0 |
| pl_framewide | 16.99 | 0.07 | 0.52 | 103 | 19.54 | 2.41 | 438 | 92893 | 23 | 183 | 0 | 0 |
| terrain_rowmajor | 16.48 | 0.00 | 0.01 | 100 | 19.32 | 2.70 | 438 | 92893 | 26 | 215 | 0 | 0 |
| mesh_lod_off | 18.07 | 0.01 | 1.60 | 110 | 20.37 | 2.16 | 438 | 152840 | 26 | 215 | 0 | 0 |
| baseline_end | 16.48 | 0.00 | 0.01 | 100 | 19.28 | 2.66 | 438 | 92893 | 26 | 215 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (6%)
- fragment shading (baseline - flat_frag): 9.40 ms (57%); vertex + raster + HSR floor 7.07 ms
- pixel-proportional work from the 1/4-area viewport: 7.54 ms (46%), rest 8.93 ms
- vertex-bound floor (flat_half_res - clear_only): 5.57 ms
- terrain: +0.01 ms (+0%) [terrain_off]
- full-detail statics: +10.47 ms (+64%) [statics_off]
- actors: +1.38 ms (+8%) [actors_off]
- object LOD: +0.02 ms (+0%) [lod_off]
- tree LOD cards: +0.01 ms (+0%) [treelod_off]
- grass: +0.02 ms (+0%) [grass_off]
- water: +0.02 ms (+0%) [water_off]
- sky + clouds: +0.01 ms (+0%) [sky_off]
- blended (effects): +1.10 ms (+7%) [blended_off]
- all alpha-tested draws: +1.44 ms (+9%) [discard_off]
- discard instruction (vs opaque): +2.87 ms (+17%) [no_discard]
- lighting/fog/grade in lit fragment programs: +8.04 ms (+49%) [unlit_frag]
- normal mapping: +7.75 ms (+47%) [no_normalmap]
- specular: +0.13 ms (+1%) [no_specular]
- terrain layers 2-5: +0.00 ms (+0%) [terrain_1layer]
- texture fetch bandwidth: +0.40 ms (+2%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.05 ms (+0%) [tex_lod_bias]
- point lights (T-P3): +4.71 ms (+29%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +9.54 ms (+58%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +9.92 ms (+60%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.52 ms saved (+3%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.01 ms saved (+0%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +1.60 ms saved (+10%) [mesh_lod_off]
- run-1 timing method vs clean: 30.56 vs 16.47 ms (+14.10 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.01 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## Summary

| pose | baseline ms | floor ms | fragment ms | pixel-proportional ms |
|---|---:|---:|---:|---:|
| riverwood_bridge | 27.16 | 1.05 | 9.37 | 8.14 |
| whiterun_vista | 21.63 | 1.05 | 8.58 | 5.17 |
| meadow_grass | 21.13 | 1.06 | 9.03 | 7.27 |
| riverwood_overlook | 24.39 | 1.05 | 8.81 | 5.51 |
| riverwood_inn | 16.47 | 1.05 | 9.40 | 7.54 |
