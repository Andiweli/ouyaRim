# GPU attribution matrix

Label: **HARDWARE**; build c79ae2a; 330 rows.

Samples per row 16, warm-up 6 frames, passes 2, run time 261.9 s.

GPU time = sampled frame, sceGxmEndScene -> fragment done, median per row, then median over passes (`clean` timing: vblank 0, display queue drained, GPU idle at scene start). Scene = sceGxmBeginScene -> done (includes vertex work overlapped with CPU submission). Spread = max - min over passes.


## riverwood_bridge

Pose [21600, -45600, -3] yaw 20.0 pitch 0.0 hour 12.0, settled at frame 167. GPU memory: CDRAM 74406/81920 KB, main 24564/32768 KB; textures 520 (no mips 0, in main 44), meshes in main 44.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 26.53 | 0.07 | 0.00 | 100 | 34.62 | 7.91 | 1176 | 492974 | 38 | 659 | 0 | 0 |
| baseline_run1 | 26.54 | 0.00 | 0.01 | 100 | 34.76 | 8.04 | 1176 | 492974 | 38 | 659 | 0 | 0 |
| clear_only | 1.05 | 0.00 | -25.48 | 4 | 4.92 | 3.71 | 0 | 0 | 2 | 0 | 1176 | 0 |
| flat_frag | 17.24 | 0.01 | -9.29 | 65 | 24.55 | 7.14 | 1176 | 492974 | 34 | 0 | 0 | 0 |
| half_res_viewport | 19.99 | 0.01 | -6.54 | 75 | 28.28 | 8.11 | 1176 | 492974 | 38 | 659 | 0 | 0 |
| flat_half_res | 15.57 | 0.01 | -10.96 | 59 | 22.89 | 7.15 | 1176 | 492974 | 34 | 0 | 0 | 0 |
| no_discard | 19.91 | 0.06 | -6.61 | 75 | 28.07 | 7.98 | 1176 | 492974 | 38 | 659 | 0 | 0 |
| unlit_frag | 20.74 | 0.02 | -5.79 | 78 | 28.54 | 7.63 | 1176 | 492974 | 38 | 207 | 0 | 0 |
| no_normalmap | 21.86 | 0.02 | -4.66 | 82 | 29.90 | 7.87 | 1176 | 492974 | 37 | 587 | 0 | 0 |
| no_specular | 25.55 | 0.01 | -0.98 | 96 | 33.76 | 8.05 | 1176 | 492974 | 37 | 659 | 0 | 0 |
| terrain_1layer | 26.20 | 0.02 | -0.33 | 99 | 34.18 | 7.83 | 1176 | 492974 | 38 | 291 | 0 | 0 |
| terrain_off | 24.50 | 0.03 | -2.03 | 92 | 31.86 | 7.18 | 978 | 391598 | 37 | 272 | 198 | 0 |
| statics_off | 15.78 | 0.03 | -10.75 | 59 | 21.20 | 5.27 | 369 | 305017 | 22 | 503 | 807 | 0 |
| occlusion_off | 26.55 | 0.01 | 0.02 | 100 | 34.60 | 7.88 | 1176 | 492974 | 38 | 659 | 0 | 0 |
| actors_off | 25.00 | 0.00 | -1.53 | 94 | 33.09 | 7.92 | 1131 | 464143 | 33 | 622 | 45 | 0 |
| lod_off | 22.77 | 0.02 | -3.75 | 86 | 30.85 | 7.93 | 1143 | 337219 | 37 | 635 | 33 | 0 |
| treelod_off | 26.23 | 0.11 | -0.29 | 99 | 34.40 | 7.99 | 1147 | 488816 | 37 | 658 | 29 | 0 |
| grass_off | 26.56 | 0.01 | 0.03 | 100 | 34.80 | 8.04 | 1176 | 492974 | 38 | 659 | 0 | 0 |
| water_off | 26.39 | 0.04 | -0.14 | 99 | 34.60 | 8.01 | 1159 | 491136 | 37 | 656 | 17 | 0 |
| sky_off | 26.00 | 0.01 | -0.53 | 98 | 34.21 | 8.04 | 1175 | 491630 | 37 | 657 | 1 | 0 |
| blended_off | 25.74 | 0.02 | -0.79 | 97 | 33.70 | 7.80 | 1112 | 477152 | 18 | 573 | 64 | 0 |
| discard_off | 17.62 | 0.01 | -8.91 | 66 | 24.51 | 6.75 | 774 | 396972 | 32 | 614 | 402 | 0 |
| tex_tiny | 25.80 | 0.00 | -0.73 | 97 | 33.91 | 7.95 | 1176 | 492974 | 38 | 5 | 0 | 0 |
| tex_lod_bias | 26.29 | 0.01 | -0.23 | 99 | 34.54 | 8.07 | 1176 | 492974 | 38 | 659 | 0 | 0 |
| depth_store | 26.79 | 0.02 | 0.26 | 101 | 35.00 | 8.05 | 1176 | 492974 | 38 | 659 | 0 | 32640 |
| no_point_lights | 24.88 | 0.01 | -1.65 | 94 | 32.49 | 7.45 | 1176 | 492974 | 35 | 648 | 0 | 0 |
| no_point_lights_unlit | 20.08 | 0.01 | -6.45 | 76 | 27.23 | 7.00 | 1176 | 492974 | 35 | 200 | 0 | 0 |
| flat_no_blend | 16.61 | 0.02 | -9.92 | 63 | 23.76 | 7.00 | 1112 | 477152 | 18 | 0 | 64 | 0 |
| pl_framewide | 33.55 | 0.04 | 7.02 | 126 | 40.25 | 6.53 | 1176 | 492974 | 34 | 644 | 0 | 0 |
| terrain_rowmajor | 27.05 | 0.01 | 0.52 | 102 | 35.44 | 8.18 | 1176 | 492974 | 38 | 659 | 0 | 0 |
| mesh_lod_off | 29.06 | 0.00 | 2.54 | 110 | 36.26 | 7.03 | 1176 | 612097 | 38 | 659 | 0 | 0 |
| vs_legacy | 27.84 | 0.02 | 1.32 | 105 | 34.77 | 6.75 | 1176 | 492974 | 38 | 659 | 0 | 0 |
| baseline_end | 26.56 | 0.07 | 0.03 | 100 | 34.62 | 7.92 | 1176 | 492974 | 38 | 659 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (4%)
- fragment shading (baseline - flat_frag): 9.29 ms (35%); vertex + raster + HSR floor 17.24 ms
- pixel-proportional work from the 1/4-area viewport: 8.71 ms (33%), rest 17.81 ms
- vertex-bound floor (flat_half_res - clear_only): 14.52 ms
- terrain: +2.03 ms (+8%) [terrain_off]
- full-detail statics: +10.75 ms (+41%) [statics_off]
- actors: +1.53 ms (+6%) [actors_off]
- object LOD: +3.75 ms (+14%) [lod_off]
- tree LOD cards: +0.29 ms (+1%) [treelod_off]
- grass: -0.03 ms (-0%) [grass_off]
- water: +0.14 ms (+1%) [water_off]
- sky + clouds: +0.53 ms (+2%) [sky_off]
- blended (effects): +0.79 ms (+3%) [blended_off]
- all alpha-tested draws: +8.91 ms (+34%) [discard_off]
- discard instruction (vs opaque): +6.61 ms (+25%) [no_discard]
- lighting/fog/grade in lit fragment programs: +5.79 ms (+22%) [unlit_frag]
- normal mapping: +4.66 ms (+18%) [no_normalmap]
- specular: +0.98 ms (+4%) [no_specular]
- terrain layers 2-5: +0.33 ms (+1%) [terrain_1layer]
- texture fetch bandwidth: +0.73 ms (+3%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.23 ms (+1%) [tex_lod_bias]
- point lights (T-P3): +1.65 ms (+6%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +6.45 ms (+24%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +9.92 ms (+37%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +7.02 ms saved (+26%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.52 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +2.54 ms saved (+10%) [mesh_lod_off]
- T-V3 per-draw block static vertex programs (legacy minus T-V3): +1.32 ms saved (+5%) [vs_legacy]
- run-1 timing method vs clean: 26.54 vs 26.53 ms (+0.01 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.03 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## whiterun_vista

Pose [24500, -30500, 1600] yaw -15.0 pitch -6.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 74564/81920 KB, main 24564/32768 KB; textures 520 (no mips 0, in main 44), meshes in main 44.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 20.91 | 0.02 | 0.00 | 100 | 25.31 | 4.21 | 667 | 376335 | 18 | 472 | 0 | 0 |
| baseline_run1 | 28.99 | 0.02 | 8.09 | 139 | 33.36 | 4.21 | 667 | 376335 | 18 | 472 | 0 | 0 |
| clear_only | 1.05 | 0.00 | -19.86 | 5 | 3.03 | 1.82 | 0 | 0 | 2 | 0 | 667 | 0 |
| flat_frag | 12.44 | 0.01 | -8.46 | 60 | 16.38 | 3.78 | 667 | 376335 | 18 | 0 | 0 | 0 |
| half_res_viewport | 17.15 | 0.01 | -3.76 | 82 | 21.61 | 4.31 | 667 | 376335 | 18 | 472 | 0 | 0 |
| flat_half_res | 12.25 | 0.01 | -8.66 | 59 | 16.18 | 3.76 | 667 | 376335 | 18 | 0 | 0 | 0 |
| no_discard | 15.88 | 0.04 | -5.03 | 76 | 20.30 | 4.28 | 667 | 376335 | 18 | 472 | 0 | 0 |
| unlit_frag | 17.34 | 0.03 | -3.57 | 83 | 21.44 | 3.94 | 667 | 376335 | 18 | 82 | 0 | 0 |
| no_normalmap | 20.36 | 0.01 | -0.55 | 97 | 24.75 | 4.24 | 667 | 376335 | 16 | 446 | 0 | 0 |
| no_specular | 20.89 | 0.02 | -0.01 | 100 | 25.33 | 4.28 | 667 | 376335 | 17 | 472 | 0 | 0 |
| terrain_1layer | 19.38 | 0.03 | -1.53 | 93 | 23.55 | 4.02 | 667 | 376335 | 18 | 117 | 0 | 0 |
| terrain_off | 15.62 | 0.02 | -5.29 | 75 | 19.12 | 3.33 | 457 | 268815 | 17 | 100 | 210 | 0 |
| statics_off | 14.49 | 0.01 | -6.42 | 69 | 17.76 | 3.12 | 299 | 247004 | 14 | 419 | 368 | 0 |
| occlusion_off | 20.93 | 0.07 | 0.02 | 100 | 25.31 | 4.22 | 667 | 376335 | 18 | 472 | 0 | 0 |
| actors_off | 20.38 | 0.05 | -0.53 | 97 | 24.76 | 4.21 | 644 | 361232 | 14 | 451 | 23 | 0 |
| lod_off | 18.68 | 0.01 | -2.23 | 89 | 23.07 | 4.21 | 647 | 257582 | 17 | 454 | 20 | 0 |
| treelod_off | 20.23 | 0.00 | -0.68 | 97 | 24.62 | 4.22 | 634 | 373131 | 17 | 471 | 33 | 0 |
| grass_off | 20.85 | 0.07 | -0.06 | 100 | 25.32 | 4.30 | 662 | 375945 | 17 | 470 | 5 | 0 |
| water_off | 20.91 | 0.09 | -0.00 | 100 | 25.41 | 4.34 | 662 | 375841 | 17 | 471 | 5 | 0 |
| sky_off | 18.94 | 0.05 | -1.97 | 91 | 23.45 | 4.31 | 666 | 374991 | 17 | 470 | 1 | 0 |
| blended_off | 20.83 | 0.01 | -0.08 | 100 | 25.30 | 4.33 | 658 | 374878 | 15 | 460 | 9 | 0 |
| discard_off | 14.73 | 0.01 | -6.18 | 70 | 18.66 | 3.79 | 476 | 314915 | 13 | 449 | 191 | 0 |
| tex_tiny | 20.14 | 0.02 | -0.77 | 96 | 24.50 | 4.21 | 667 | 376335 | 18 | 5 | 0 | 0 |
| tex_lod_bias | 20.62 | 0.03 | -0.28 | 99 | 25.09 | 4.30 | 667 | 376335 | 18 | 472 | 0 | 0 |
| depth_store | 21.14 | 0.03 | 0.23 | 101 | 25.59 | 4.30 | 667 | 376335 | 18 | 472 | 0 | 32640 |
| no_point_lights | 20.90 | 0.01 | -0.01 | 100 | 25.36 | 4.31 | 667 | 376335 | 18 | 472 | 0 | 0 |
| no_point_lights_unlit | 17.38 | 0.04 | -3.52 | 83 | 21.48 | 3.95 | 667 | 376335 | 18 | 82 | 0 | 0 |
| flat_no_blend | 12.37 | 0.02 | -8.54 | 59 | 16.25 | 3.74 | 658 | 374878 | 15 | 0 | 9 | 0 |
| pl_framewide | 20.96 | 0.02 | 0.05 | 100 | 25.42 | 4.31 | 667 | 376335 | 18 | 472 | 0 | 0 |
| terrain_rowmajor | 21.43 | 0.03 | 0.52 | 102 | 25.92 | 4.31 | 667 | 376335 | 18 | 472 | 0 | 0 |
| mesh_lod_off | 21.91 | 0.00 | 1.00 | 105 | 25.89 | 3.83 | 667 | 429959 | 18 | 472 | 0 | 0 |
| vs_legacy | 21.84 | 0.04 | 0.93 | 104 | 25.58 | 3.58 | 667 | 376335 | 18 | 472 | 0 | 0 |
| baseline_end | 20.92 | 0.04 | 0.01 | 100 | 25.29 | 4.22 | 667 | 376335 | 18 | 472 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (5%)
- fragment shading (baseline - flat_frag): 8.46 ms (40%); vertex + raster + HSR floor 12.44 ms
- pixel-proportional work from the 1/4-area viewport: 5.01 ms (24%), rest 15.90 ms
- vertex-bound floor (flat_half_res - clear_only): 11.20 ms
- terrain: +5.29 ms (+25%) [terrain_off]
- full-detail statics: +6.42 ms (+31%) [statics_off]
- actors: +0.53 ms (+3%) [actors_off]
- object LOD: +2.23 ms (+11%) [lod_off]
- tree LOD cards: +0.68 ms (+3%) [treelod_off]
- grass: +0.06 ms (+0%) [grass_off]
- water: +0.00 ms (+0%) [water_off]
- sky + clouds: +1.97 ms (+9%) [sky_off]
- blended (effects): +0.08 ms (+0%) [blended_off]
- all alpha-tested draws: +6.18 ms (+30%) [discard_off]
- discard instruction (vs opaque): +5.03 ms (+24%) [no_discard]
- lighting/fog/grade in lit fragment programs: +3.57 ms (+17%) [unlit_frag]
- normal mapping: +0.55 ms (+3%) [no_normalmap]
- specular: +0.01 ms (+0%) [no_specular]
- terrain layers 2-5: +1.53 ms (+7%) [terrain_1layer]
- texture fetch bandwidth: +0.77 ms (+4%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.28 ms (+1%) [tex_lod_bias]
- point lights (T-P3): +0.01 ms (+0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +3.52 ms (+17%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +8.54 ms (+41%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.05 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.52 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +1.00 ms saved (+5%) [mesh_lod_off]
- T-V3 per-draw block static vertex programs (legacy minus T-V3): +0.93 ms saved (+4%) [vs_legacy]
- run-1 timing method vs clean: 28.99 vs 20.91 ms (+8.09 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.01 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## meadow_grass

Pose [14336, -22528, -3280] yaw 0.0 pitch -8.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 76878/81920 KB, main 23074/32768 KB; textures 545 (no mips 0, in main 39), meshes in main 39.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 20.59 | 0.01 | 0.00 | 100 | 27.25 | 6.51 | 1060 | 295518 | 22 | 408 | 0 | 0 |
| baseline_run1 | 26.62 | 0.03 | 6.03 | 129 | 33.38 | 6.65 | 1060 | 295518 | 22 | 408 | 0 | 0 |
| clear_only | 1.06 | 0.00 | -19.53 | 5 | 4.15 | 2.95 | 0 | 0 | 2 | 0 | 1060 | 0 |
| flat_frag | 11.65 | 0.00 | -8.95 | 57 | 17.75 | 5.98 | 1060 | 295518 | 20 | 0 | 0 | 0 |
| half_res_viewport | 14.89 | 0.01 | -5.71 | 72 | 21.72 | 6.67 | 1060 | 295518 | 22 | 408 | 0 | 0 |
| flat_half_res | 10.74 | 0.01 | -9.85 | 52 | 16.89 | 5.98 | 1060 | 295518 | 20 | 0 | 0 | 0 |
| no_discard | 15.10 | 0.03 | -5.49 | 73 | 21.87 | 6.60 | 1060 | 295518 | 22 | 408 | 0 | 0 |
| unlit_frag | 16.10 | 0.02 | -4.49 | 78 | 22.62 | 6.34 | 1060 | 295518 | 22 | 143 | 0 | 0 |
| no_normalmap | 19.23 | 0.04 | -1.36 | 93 | 25.85 | 6.45 | 1060 | 295518 | 20 | 347 | 0 | 0 |
| no_specular | 20.10 | 0.08 | -0.49 | 98 | 26.85 | 6.59 | 1060 | 295518 | 21 | 408 | 0 | 0 |
| terrain_1layer | 18.34 | 0.04 | -2.25 | 89 | 25.14 | 6.61 | 1060 | 295518 | 22 | 213 | 0 | 0 |
| terrain_off | 17.62 | 0.02 | -2.97 | 86 | 23.95 | 6.18 | 939 | 233566 | 21 | 198 | 121 | 0 |
| statics_off | 13.60 | 0.05 | -7.00 | 66 | 17.62 | 3.91 | 212 | 188842 | 18 | 264 | 848 | 0 |
| occlusion_off | 20.59 | 0.01 | -0.00 | 100 | 27.29 | 6.53 | 1060 | 295518 | 22 | 408 | 0 | 0 |
| actors_off | 19.94 | 0.09 | -0.66 | 97 | 26.68 | 6.56 | 1035 | 276185 | 18 | 386 | 25 | 0 |
| lod_off | 18.24 | 0.01 | -2.36 | 89 | 25.01 | 6.61 | 1044 | 202750 | 21 | 390 | 16 | 0 |
| treelod_off | 20.00 | 0.04 | -0.59 | 97 | 26.77 | 6.61 | 1035 | 291800 | 21 | 407 | 25 | 0 |
| grass_off | 19.02 | 0.00 | -1.57 | 92 | 25.87 | 6.65 | 1048 | 287132 | 21 | 405 | 12 | 0 |
| water_off | 20.56 | 0.06 | -0.03 | 100 | 27.41 | 6.65 | 1053 | 294894 | 19 | 407 | 7 | 0 |
| sky_off | 19.25 | 0.14 | -1.34 | 93 | 26.03 | 6.65 | 1059 | 294174 | 21 | 406 | 1 | 0 |
| blended_off | 20.43 | 0.07 | -0.16 | 99 | 27.25 | 6.64 | 1048 | 293540 | 17 | 391 | 12 | 0 |
| discard_off | 13.98 | 0.03 | -6.61 | 68 | 19.75 | 5.63 | 736 | 242262 | 17 | 362 | 324 | 0 |
| tex_tiny | 19.43 | 0.03 | -1.17 | 94 | 26.23 | 6.64 | 1060 | 295518 | 22 | 5 | 0 | 0 |
| tex_lod_bias | 19.97 | 0.08 | -0.63 | 97 | 26.81 | 6.67 | 1060 | 295518 | 22 | 408 | 0 | 0 |
| depth_store | 20.80 | 0.06 | 0.21 | 101 | 27.66 | 6.67 | 1060 | 295518 | 22 | 408 | 0 | 32640 |
| no_point_lights | 20.60 | 0.03 | 0.01 | 100 | 27.45 | 6.66 | 1060 | 295518 | 22 | 408 | 0 | 0 |
| no_point_lights_unlit | 16.06 | 0.03 | -4.53 | 78 | 22.49 | 6.31 | 1060 | 295518 | 22 | 143 | 0 | 0 |
| flat_no_blend | 11.55 | 0.01 | -9.05 | 56 | 17.67 | 5.95 | 1048 | 293540 | 17 | 0 | 12 | 0 |
| pl_framewide | 20.61 | 0.02 | 0.01 | 100 | 27.46 | 6.68 | 1060 | 295518 | 22 | 408 | 0 | 0 |
| terrain_rowmajor | 20.88 | 0.04 | 0.29 | 101 | 27.73 | 6.67 | 1060 | 295518 | 22 | 408 | 0 | 0 |
| mesh_lod_off | 22.94 | 0.06 | 2.34 | 111 | 28.67 | 5.55 | 1064 | 426209 | 22 | 409 | 0 | 0 |
| vs_legacy | 21.50 | 0.00 | 0.91 | 104 | 27.12 | 5.42 | 1060 | 295518 | 22 | 408 | 0 | 0 |
| baseline_end | 20.58 | 0.01 | -0.02 | 100 | 27.28 | 6.53 | 1060 | 295518 | 22 | 408 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.06 ms (5%)
- fragment shading (baseline - flat_frag): 8.95 ms (43%); vertex + raster + HSR floor 11.65 ms
- pixel-proportional work from the 1/4-area viewport: 7.61 ms (37%), rest 12.98 ms
- vertex-bound floor (flat_half_res - clear_only): 9.68 ms
- terrain: +2.97 ms (+14%) [terrain_off]
- full-detail statics: +7.00 ms (+34%) [statics_off]
- actors: +0.66 ms (+3%) [actors_off]
- object LOD: +2.36 ms (+11%) [lod_off]
- tree LOD cards: +0.59 ms (+3%) [treelod_off]
- grass: +1.57 ms (+8%) [grass_off]
- water: +0.03 ms (+0%) [water_off]
- sky + clouds: +1.34 ms (+7%) [sky_off]
- blended (effects): +0.16 ms (+1%) [blended_off]
- all alpha-tested draws: +6.61 ms (+32%) [discard_off]
- discard instruction (vs opaque): +5.49 ms (+27%) [no_discard]
- lighting/fog/grade in lit fragment programs: +4.49 ms (+22%) [unlit_frag]
- normal mapping: +1.36 ms (+7%) [no_normalmap]
- specular: +0.49 ms (+2%) [no_specular]
- terrain layers 2-5: +2.25 ms (+11%) [terrain_1layer]
- texture fetch bandwidth: +1.17 ms (+6%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.63 ms (+3%) [tex_lod_bias]
- point lights (T-P3): -0.01 ms (-0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +4.53 ms (+22%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +9.05 ms (+44%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.01 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.29 ms saved (+1%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +2.34 ms saved (+11%) [mesh_lod_off]
- T-V3 per-draw block static vertex programs (legacy minus T-V3): +0.91 ms saved (+4%) [vs_legacy]
- run-1 timing method vs clean: 26.62 vs 20.59 ms (+6.03 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.02 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_overlook

Pose [17500, -53500, 4600] yaw 30.0 pitch -15.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 78610/81920 KB, main 23796/32768 KB; textures 581 (no mips 0, in main 38), meshes in main 40.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 22.78 | 0.01 | 0.00 | 100 | 30.30 | 7.36 | 1201 | 402467 | 22 | 373 | 0 | 0 |
| baseline_run1 | 25.72 | 0.14 | 2.94 | 113 | 33.37 | 7.48 | 1201 | 402467 | 22 | 373 | 0 | 0 |
| clear_only | 1.05 | 0.00 | -21.73 | 5 | 4.66 | 3.45 | 0 | 0 | 2 | 0 | 1201 | 0 |
| flat_frag | 14.21 | 0.02 | -8.56 | 62 | 21.20 | 6.82 | 1201 | 402467 | 22 | 0 | 0 | 0 |
| half_res_viewport | 18.26 | 0.07 | -4.52 | 80 | 25.94 | 7.53 | 1201 | 402467 | 22 | 373 | 0 | 0 |
| flat_half_res | 13.71 | 0.01 | -9.07 | 60 | 20.67 | 6.81 | 1201 | 402467 | 22 | 0 | 0 | 0 |
| no_discard | 17.50 | 0.01 | -5.28 | 77 | 25.07 | 7.42 | 1201 | 402467 | 22 | 373 | 0 | 0 |
| unlit_frag | 17.79 | 0.01 | -4.99 | 78 | 25.13 | 7.17 | 1201 | 402467 | 22 | 126 | 0 | 0 |
| no_normalmap | 21.12 | 0.04 | -1.65 | 93 | 28.62 | 7.33 | 1201 | 402467 | 20 | 326 | 0 | 0 |
| no_specular | 22.21 | 0.01 | -0.57 | 97 | 29.82 | 7.44 | 1201 | 402467 | 21 | 373 | 0 | 0 |
| terrain_1layer | 20.41 | 0.02 | -2.37 | 90 | 27.95 | 7.38 | 1201 | 402467 | 22 | 185 | 0 | 0 |
| terrain_off | 19.91 | 0.01 | -2.87 | 87 | 27.02 | 6.96 | 1074 | 337443 | 21 | 169 | 127 | 0 |
| statics_off | 13.95 | 0.01 | -8.82 | 61 | 18.57 | 4.47 | 264 | 244075 | 18 | 260 | 937 | 0 |
| occlusion_off | 22.78 | 0.04 | 0.00 | 100 | 30.28 | 7.36 | 1201 | 402467 | 22 | 373 | 0 | 0 |
| actors_off | 22.34 | 0.01 | -0.44 | 98 | 29.98 | 7.48 | 1178 | 387364 | 18 | 352 | 23 | 0 |
| lod_off | 19.33 | 0.04 | -3.45 | 85 | 26.92 | 7.42 | 1176 | 247671 | 21 | 349 | 25 | 0 |
| treelod_off | 21.37 | 0.04 | -1.41 | 94 | 28.90 | 7.39 | 1134 | 397385 | 21 | 372 | 67 | 0 |
| grass_off | 22.72 | 0.02 | -0.05 | 100 | 30.43 | 7.54 | 1199 | 402413 | 21 | 371 | 2 | 0 |
| water_off | 22.63 | 0.01 | -0.15 | 99 | 30.30 | 7.51 | 1188 | 401373 | 19 | 372 | 13 | 0 |
| sky_off | 22.02 | 0.01 | -0.76 | 97 | 29.77 | 7.59 | 1200 | 401123 | 21 | 371 | 1 | 0 |
| blended_off | 22.55 | 0.02 | -0.23 | 99 | 30.15 | 7.45 | 1189 | 399787 | 18 | 359 | 12 | 0 |
| discard_off | 15.69 | 0.02 | -7.08 | 69 | 21.95 | 6.10 | 729 | 323886 | 16 | 331 | 472 | 0 |
| tex_tiny | 21.54 | 0.04 | -1.24 | 95 | 29.25 | 7.54 | 1201 | 402467 | 22 | 5 | 0 | 0 |
| tex_lod_bias | 21.81 | 0.01 | -0.97 | 96 | 29.52 | 7.55 | 1201 | 402467 | 22 | 373 | 0 | 0 |
| depth_store | 23.01 | 0.02 | 0.23 | 101 | 30.74 | 7.56 | 1201 | 402467 | 22 | 373 | 0 | 32640 |
| no_point_lights | 22.76 | 0.01 | -0.02 | 100 | 30.51 | 7.58 | 1201 | 402467 | 22 | 373 | 0 | 0 |
| no_point_lights_unlit | 17.78 | 0.03 | -5.00 | 78 | 25.16 | 7.21 | 1201 | 402467 | 22 | 126 | 0 | 0 |
| flat_no_blend | 14.04 | 0.04 | -8.73 | 62 | 21.10 | 6.91 | 1189 | 399787 | 18 | 0 | 12 | 0 |
| pl_framewide | 22.77 | 0.02 | -0.01 | 100 | 30.49 | 7.55 | 1201 | 402467 | 22 | 373 | 0 | 0 |
| terrain_rowmajor | 23.12 | 0.04 | 0.34 | 101 | 30.89 | 7.58 | 1201 | 402467 | 22 | 373 | 0 | 0 |
| mesh_lod_off | 26.33 | 0.03 | 3.56 | 116 | 32.61 | 6.10 | 1203 | 571216 | 22 | 373 | 0 | 0 |
| vs_legacy | 24.14 | 0.02 | 1.36 | 106 | 30.56 | 6.25 | 1201 | 402467 | 22 | 373 | 0 | 0 |
| baseline_end | 22.77 | 0.01 | -0.01 | 100 | 30.38 | 7.48 | 1201 | 402467 | 22 | 373 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (5%)
- fragment shading (baseline - flat_frag): 8.56 ms (38%); vertex + raster + HSR floor 14.21 ms
- pixel-proportional work from the 1/4-area viewport: 6.02 ms (26%), rest 16.76 ms
- vertex-bound floor (flat_half_res - clear_only): 12.66 ms
- terrain: +2.87 ms (+13%) [terrain_off]
- full-detail statics: +8.82 ms (+39%) [statics_off]
- actors: +0.44 ms (+2%) [actors_off]
- object LOD: +3.45 ms (+15%) [lod_off]
- tree LOD cards: +1.41 ms (+6%) [treelod_off]
- grass: +0.05 ms (+0%) [grass_off]
- water: +0.15 ms (+1%) [water_off]
- sky + clouds: +0.76 ms (+3%) [sky_off]
- blended (effects): +0.23 ms (+1%) [blended_off]
- all alpha-tested draws: +7.08 ms (+31%) [discard_off]
- discard instruction (vs opaque): +5.28 ms (+23%) [no_discard]
- lighting/fog/grade in lit fragment programs: +4.99 ms (+22%) [unlit_frag]
- normal mapping: +1.65 ms (+7%) [no_normalmap]
- specular: +0.57 ms (+3%) [no_specular]
- terrain layers 2-5: +2.37 ms (+10%) [terrain_1layer]
- texture fetch bandwidth: +1.24 ms (+5%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.97 ms (+4%) [tex_lod_bias]
- point lights (T-P3): +0.02 ms (+0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +5.00 ms (+22%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +8.73 ms (+38%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): -0.01 ms saved (-0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.34 ms saved (+1%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +3.56 ms saved (+16%) [mesh_lod_off]
- T-V3 per-draw block static vertex programs (legacy minus T-V3): +1.36 ms saved (+6%) [vs_legacy]
- run-1 timing method vs clean: 25.72 vs 22.78 ms (+2.94 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.01 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_inn

Pose [-285, -168, 118] yaw -60.0 pitch -5.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 76056/81920 KB, main 23319/32768 KB; textures 646 (no mips 0, in main 49), meshes in main 29.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 16.39 | 0.00 | 0.00 | 100 | 19.31 | 2.78 | 438 | 99352 | 26 | 215 | 0 | 0 |
| baseline_run1 | 30.44 | 0.02 | 14.05 | 186 | 33.36 | 2.77 | 438 | 99352 | 26 | 215 | 0 | 0 |
| clear_only | 1.05 | 0.00 | -15.34 | 6 | 2.70 | 1.50 | 0 | 0 | 2 | 0 | 438 | 0 |
| flat_frag | 7.13 | 0.01 | -9.26 | 43 | 9.82 | 2.55 | 438 | 99352 | 26 | 0 | 0 | 0 |
| half_res_viewport | 10.96 | 0.02 | -5.43 | 67 | 13.95 | 2.83 | 438 | 99352 | 26 | 215 | 0 | 0 |
| flat_half_res | 6.70 | 0.01 | -9.69 | 41 | 9.40 | 2.55 | 438 | 99352 | 26 | 0 | 0 | 0 |
| no_discard | 12.54 | 0.01 | -3.85 | 77 | 15.53 | 2.81 | 438 | 99352 | 26 | 215 | 0 | 0 |
| unlit_frag | 8.44 | 0.02 | -7.95 | 52 | 11.30 | 2.71 | 438 | 99352 | 26 | 125 | 0 | 0 |
| no_normalmap | 8.98 | 0.02 | -7.41 | 55 | 11.84 | 2.70 | 438 | 99352 | 25 | 125 | 0 | 0 |
| no_specular | 16.30 | 0.03 | -0.09 | 99 | 19.25 | 2.79 | 438 | 99352 | 25 | 215 | 0 | 0 |
| terrain_1layer | 16.43 | 0.02 | 0.04 | 100 | 19.40 | 2.83 | 438 | 99352 | 26 | 215 | 0 | 0 |
| terrain_off | 16.41 | 0.00 | 0.02 | 100 | 19.40 | 2.82 | 438 | 99352 | 26 | 215 | 0 | 0 |
| statics_off | 6.82 | 0.00 | -9.58 | 42 | 8.78 | 1.81 | 77 | 34344 | 18 | 59 | 361 | 0 |
| occlusion_off | 16.42 | 0.01 | 0.03 | 100 | 19.34 | 2.78 | 438 | 99352 | 26 | 215 | 0 | 0 |
| actors_off | 15.22 | 0.00 | -1.18 | 93 | 17.97 | 2.61 | 378 | 66240 | 20 | 170 | 60 | 0 |
| lod_off | 16.40 | 0.00 | 0.01 | 100 | 19.39 | 2.85 | 438 | 99352 | 26 | 215 | 0 | 0 |
| treelod_off | 16.42 | 0.03 | 0.02 | 100 | 19.41 | 2.83 | 438 | 99352 | 26 | 215 | 0 | 0 |
| grass_off | 16.42 | 0.04 | 0.03 | 100 | 19.39 | 2.83 | 438 | 99352 | 26 | 215 | 0 | 0 |
| water_off | 16.43 | 0.01 | 0.03 | 100 | 19.40 | 2.82 | 438 | 99352 | 26 | 215 | 0 | 0 |
| sky_off | 16.39 | 0.02 | 0.00 | 100 | 19.43 | 2.86 | 438 | 99352 | 26 | 215 | 0 | 0 |
| blended_off | 15.33 | 0.01 | -1.06 | 94 | 18.16 | 2.69 | 401 | 94256 | 12 | 177 | 37 | 0 |
| discard_off | 14.72 | 0.02 | -1.67 | 90 | 17.55 | 2.68 | 393 | 87380 | 21 | 198 | 45 | 0 |
| tex_tiny | 16.01 | 0.01 | -0.38 | 98 | 18.94 | 2.78 | 438 | 99352 | 26 | 2 | 0 | 0 |
| tex_lod_bias | 16.38 | 0.02 | -0.01 | 100 | 19.39 | 2.85 | 438 | 99352 | 26 | 215 | 0 | 0 |
| depth_store | 16.60 | 0.01 | 0.21 | 101 | 19.60 | 2.85 | 438 | 99352 | 26 | 215 | 0 | 32640 |
| no_point_lights | 11.31 | 0.01 | -5.08 | 69 | 14.32 | 2.85 | 438 | 99352 | 24 | 185 | 0 | 0 |
| no_point_lights_unlit | 6.65 | 0.01 | -9.74 | 41 | 9.50 | 2.70 | 438 | 99352 | 24 | 109 | 0 | 0 |
| flat_no_blend | 6.58 | 0.00 | -9.82 | 40 | 9.16 | 2.43 | 401 | 94256 | 12 | 0 | 37 | 0 |
| pl_framewide | 16.71 | 0.03 | 0.32 | 102 | 19.25 | 2.39 | 438 | 99352 | 23 | 183 | 0 | 0 |
| terrain_rowmajor | 16.41 | 0.04 | 0.02 | 100 | 19.39 | 2.82 | 438 | 99352 | 26 | 215 | 0 | 0 |
| mesh_lod_off | 17.56 | 0.06 | 1.17 | 107 | 20.04 | 2.31 | 438 | 152840 | 26 | 215 | 0 | 0 |
| vs_legacy | 16.51 | 0.01 | 0.12 | 101 | 19.37 | 2.71 | 438 | 99352 | 26 | 215 | 0 | 0 |
| baseline_end | 16.41 | 0.03 | 0.02 | 100 | 19.34 | 2.78 | 438 | 99352 | 26 | 215 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (6%)
- fragment shading (baseline - flat_frag): 9.26 ms (57%); vertex + raster + HSR floor 7.13 ms
- pixel-proportional work from the 1/4-area viewport: 7.24 ms (44%), rest 9.15 ms
- vertex-bound floor (flat_half_res - clear_only): 5.65 ms
- terrain: -0.02 ms (-0%) [terrain_off]
- full-detail statics: +9.58 ms (+58%) [statics_off]
- actors: +1.18 ms (+7%) [actors_off]
- object LOD: -0.01 ms (-0%) [lod_off]
- tree LOD cards: -0.02 ms (-0%) [treelod_off]
- grass: -0.03 ms (-0%) [grass_off]
- water: -0.03 ms (-0%) [water_off]
- sky + clouds: -0.00 ms (-0%) [sky_off]
- blended (effects): +1.06 ms (+6%) [blended_off]
- all alpha-tested draws: +1.67 ms (+10%) [discard_off]
- discard instruction (vs opaque): +3.85 ms (+23%) [no_discard]
- lighting/fog/grade in lit fragment programs: +7.95 ms (+48%) [unlit_frag]
- normal mapping: +7.41 ms (+45%) [no_normalmap]
- specular: +0.09 ms (+1%) [no_specular]
- terrain layers 2-5: -0.04 ms (-0%) [terrain_1layer]
- texture fetch bandwidth: +0.38 ms (+2%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.01 ms (+0%) [tex_lod_bias]
- point lights (T-P3): +5.08 ms (+31%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +9.74 ms (+59%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +9.82 ms (+60%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.32 ms saved (+2%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.02 ms saved (+0%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +1.17 ms saved (+7%) [mesh_lod_off]
- T-V3 per-draw block static vertex programs (legacy minus T-V3): +0.12 ms saved (+1%) [vs_legacy]
- run-1 timing method vs clean: 30.44 vs 16.39 ms (+14.05 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.02 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## Summary

| pose | baseline ms | floor ms | fragment ms | pixel-proportional ms |
|---|---:|---:|---:|---:|
| riverwood_bridge | 26.53 | 1.05 | 9.29 | 8.71 |
| whiterun_vista | 20.91 | 1.05 | 8.46 | 5.01 |
| meadow_grass | 20.59 | 1.06 | 8.95 | 7.61 |
| riverwood_overlook | 22.78 | 1.05 | 8.56 | 6.02 |
| riverwood_inn | 16.39 | 1.05 | 9.26 | 7.24 |
