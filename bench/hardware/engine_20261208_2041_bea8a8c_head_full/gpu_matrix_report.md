# GPU attribution matrix

Label: **HARDWARE**; build bea8a8c; 320 rows.

Samples per row 16, warm-up 6 frames, passes 2, run time 254.6 s.

GPU time = sampled frame, sceGxmEndScene -> fragment done, median per row, then median over passes (`clean` timing: vblank 0, display queue drained, GPU idle at scene start). Scene = sceGxmBeginScene -> done (includes vertex work overlapped with CPU submission). Spread = max - min over passes.


## riverwood_bridge

Pose [21600, -45600, -3] yaw 20.0 pitch 0.0 hour 12.0, settled at frame 167. GPU memory: CDRAM 74719/81920 KB, main 24095/32768 KB; textures 522 (no mips 0, in main 42), meshes in main 43.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 27.86 | 0.02 | 0.00 | 100 | 34.71 | 6.67 | 1176 | 492974 | 38 | 663 | 0 | 0 |
| baseline_run1 | 27.87 | 0.00 | 0.01 | 100 | 34.85 | 6.82 | 1176 | 492974 | 38 | 663 | 0 | 0 |
| clear_only | 1.06 | 0.00 | -26.80 | 4 | 4.89 | 3.68 | 0 | 0 | 2 | 0 | 1176 | 0 |
| flat_frag | 18.63 | 0.06 | -9.23 | 67 | 24.66 | 5.87 | 1176 | 492974 | 34 | 0 | 0 | 0 |
| half_res_viewport | 21.85 | 0.01 | -6.01 | 78 | 28.86 | 6.90 | 1176 | 492974 | 38 | 663 | 0 | 0 |
| flat_half_res | 17.13 | 0.01 | -10.73 | 61 | 23.19 | 5.89 | 1176 | 492974 | 34 | 0 | 0 | 0 |
| no_discard | 21.25 | 0.00 | -6.61 | 76 | 28.17 | 6.74 | 1176 | 492974 | 38 | 663 | 0 | 0 |
| unlit_frag | 22.15 | 0.11 | -5.71 | 79 | 28.73 | 6.42 | 1176 | 492974 | 38 | 205 | 0 | 0 |
| no_normalmap | 22.97 | 0.00 | -4.89 | 82 | 29.94 | 6.79 | 1176 | 492974 | 37 | 591 | 0 | 0 |
| no_specular | 26.82 | 0.04 | -1.04 | 96 | 33.78 | 6.79 | 1176 | 492974 | 37 | 663 | 0 | 0 |
| terrain_1layer | 27.51 | 0.01 | -0.35 | 99 | 34.23 | 6.55 | 1176 | 492974 | 38 | 289 | 0 | 0 |
| terrain_off | 25.73 | 0.03 | -2.13 | 92 | 32.07 | 6.14 | 978 | 391598 | 37 | 272 | 198 | 0 |
| statics_off | 16.36 | 0.01 | -11.49 | 59 | 21.58 | 5.05 | 369 | 305017 | 22 | 507 | 807 | 0 |
| occlusion_off | 27.88 | 0.06 | 0.02 | 100 | 34.69 | 6.67 | 1176 | 492974 | 38 | 663 | 0 | 0 |
| actors_off | 26.24 | 0.06 | -1.62 | 94 | 33.06 | 6.66 | 1131 | 464143 | 33 | 626 | 45 | 0 |
| lod_off | 23.70 | 0.01 | -4.16 | 85 | 30.63 | 6.78 | 1143 | 337219 | 37 | 639 | 33 | 0 |
| treelod_off | 27.56 | 0.01 | -0.29 | 99 | 34.50 | 6.79 | 1147 | 488816 | 37 | 662 | 29 | 0 |
| grass_off | 27.87 | 0.02 | 0.02 | 100 | 34.89 | 6.84 | 1176 | 492974 | 38 | 663 | 0 | 0 |
| water_off | 27.76 | 0.02 | -0.10 | 100 | 34.73 | 6.81 | 1159 | 491136 | 37 | 660 | 17 | 0 |
| sky_off | 27.32 | 0.01 | -0.54 | 98 | 34.35 | 6.86 | 1175 | 491630 | 37 | 661 | 1 | 0 |
| blended_off | 27.06 | 0.00 | -0.80 | 97 | 33.84 | 6.62 | 1112 | 477152 | 18 | 577 | 64 | 0 |
| discard_off | 18.63 | 0.02 | -9.23 | 67 | 24.76 | 5.97 | 774 | 396972 | 32 | 618 | 402 | 0 |
| tex_tiny | 27.14 | 0.05 | -0.72 | 97 | 34.02 | 6.73 | 1176 | 492974 | 38 | 5 | 0 | 0 |
| tex_lod_bias | 27.61 | 0.00 | -0.24 | 99 | 34.64 | 6.87 | 1176 | 492974 | 38 | 663 | 0 | 0 |
| depth_store | 28.13 | 0.02 | 0.27 | 101 | 35.17 | 6.86 | 1176 | 492974 | 38 | 663 | 0 | 32640 |
| no_point_lights | 26.27 | 0.03 | -1.59 | 94 | 32.74 | 6.31 | 1176 | 492974 | 35 | 652 | 0 | 0 |
| no_point_lights_unlit | 21.46 | 0.03 | -6.39 | 77 | 27.45 | 5.82 | 1176 | 492974 | 35 | 198 | 0 | 0 |
| flat_no_blend | 17.88 | 0.05 | -9.97 | 64 | 23.77 | 5.72 | 1112 | 477152 | 18 | 0 | 64 | 0 |
| pl_framewide | 33.86 | 0.01 | 6.00 | 122 | 40.46 | 6.44 | 1176 | 492974 | 34 | 648 | 0 | 0 |
| terrain_rowmajor | 28.50 | 0.04 | 0.64 | 102 | 35.54 | 6.87 | 1176 | 492974 | 38 | 663 | 0 | 0 |
| mesh_lod_off | 31.26 | 0.02 | 3.40 | 112 | 37.30 | 5.84 | 1176 | 612097 | 38 | 663 | 0 | 0 |
| baseline_end | 27.83 | 0.01 | -0.03 | 100 | 34.68 | 6.68 | 1176 | 492974 | 38 | 663 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.06 ms (4%)
- fragment shading (baseline - flat_frag): 9.23 ms (33%); vertex + raster + HSR floor 18.63 ms
- pixel-proportional work from the 1/4-area viewport: 8.01 ms (29%), rest 19.85 ms
- vertex-bound floor (flat_half_res - clear_only): 16.07 ms
- terrain: +2.13 ms (+8%) [terrain_off]
- full-detail statics: +11.49 ms (+41%) [statics_off]
- actors: +1.62 ms (+6%) [actors_off]
- object LOD: +4.16 ms (+15%) [lod_off]
- tree LOD cards: +0.29 ms (+1%) [treelod_off]
- grass: -0.02 ms (-0%) [grass_off]
- water: +0.10 ms (+0%) [water_off]
- sky + clouds: +0.54 ms (+2%) [sky_off]
- blended (effects): +0.80 ms (+3%) [blended_off]
- all alpha-tested draws: +9.23 ms (+33%) [discard_off]
- discard instruction (vs opaque): +6.61 ms (+24%) [no_discard]
- lighting/fog/grade in lit fragment programs: +5.71 ms (+21%) [unlit_frag]
- normal mapping: +4.89 ms (+18%) [no_normalmap]
- specular: +1.04 ms (+4%) [no_specular]
- terrain layers 2-5: +0.35 ms (+1%) [terrain_1layer]
- texture fetch bandwidth: +0.72 ms (+3%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.24 ms (+1%) [tex_lod_bias]
- point lights (T-P3): +1.59 ms (+6%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +6.39 ms (+23%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +9.97 ms (+36%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +6.00 ms saved (+22%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.64 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +3.40 ms saved (+12%) [mesh_lod_off]
- run-1 timing method vs clean: 27.87 vs 27.86 ms (+0.01 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.03 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## whiterun_vista

Pose [24500, -30500, 1600] yaw -15.0 pitch -6.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 74903/81920 KB, main 24095/32768 KB; textures 522 (no mips 0, in main 42), meshes in main 43.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 21.88 | 0.01 | 0.00 | 100 | 25.61 | 3.59 | 667 | 376335 | 18 | 473 | 0 | 0 |
| baseline_run1 | 29.66 | 0.01 | 7.78 | 136 | 33.36 | 3.54 | 667 | 376335 | 18 | 473 | 0 | 0 |
| clear_only | 1.06 | 0.01 | -20.82 | 5 | 3.03 | 1.82 | 0 | 0 | 2 | 0 | 667 | 0 |
| flat_frag | 13.35 | 0.04 | -8.53 | 61 | 16.58 | 3.06 | 667 | 376335 | 18 | 0 | 0 | 0 |
| half_res_viewport | 18.27 | 0.01 | -3.61 | 83 | 22.05 | 3.67 | 667 | 376335 | 18 | 473 | 0 | 0 |
| flat_half_res | 13.13 | 0.04 | -8.75 | 60 | 16.34 | 3.07 | 667 | 376335 | 18 | 0 | 0 | 0 |
| no_discard | 16.80 | 0.05 | -5.07 | 77 | 20.58 | 3.63 | 667 | 376335 | 18 | 473 | 0 | 0 |
| unlit_frag | 18.27 | 0.03 | -3.61 | 83 | 21.73 | 3.28 | 667 | 376335 | 18 | 85 | 0 | 0 |
| no_normalmap | 21.21 | 0.01 | -0.66 | 97 | 25.02 | 3.62 | 667 | 376335 | 16 | 447 | 0 | 0 |
| no_specular | 21.82 | 0.00 | -0.06 | 100 | 25.64 | 3.65 | 667 | 376335 | 17 | 473 | 0 | 0 |
| terrain_1layer | 20.30 | 0.01 | -1.58 | 93 | 23.83 | 3.35 | 667 | 376335 | 18 | 120 | 0 | 0 |
| terrain_off | 16.55 | 0.00 | -5.33 | 76 | 19.60 | 2.89 | 457 | 268815 | 17 | 100 | 210 | 0 |
| statics_off | 14.89 | 0.02 | -6.99 | 68 | 17.97 | 2.92 | 299 | 247004 | 14 | 420 | 368 | 0 |
| occlusion_off | 21.91 | 0.05 | 0.03 | 100 | 25.68 | 3.58 | 667 | 376335 | 18 | 473 | 0 | 0 |
| actors_off | 21.30 | 0.02 | -0.58 | 97 | 25.03 | 3.57 | 644 | 361232 | 14 | 452 | 23 | 0 |
| lod_off | 19.25 | 0.01 | -2.63 | 88 | 22.99 | 3.60 | 647 | 257582 | 17 | 455 | 20 | 0 |
| treelod_off | 21.12 | 0.08 | -0.75 | 97 | 24.85 | 3.58 | 634 | 373131 | 17 | 472 | 33 | 0 |
| grass_off | 21.86 | 0.01 | -0.02 | 100 | 25.70 | 3.70 | 662 | 375945 | 17 | 471 | 5 | 0 |
| water_off | 21.85 | 0.00 | -0.03 | 100 | 25.75 | 3.71 | 662 | 375841 | 17 | 472 | 5 | 0 |
| sky_off | 19.85 | 0.05 | -2.03 | 91 | 23.70 | 3.69 | 666 | 374991 | 17 | 471 | 1 | 0 |
| blended_off | 21.80 | 0.00 | -0.08 | 100 | 25.58 | 3.62 | 658 | 374878 | 15 | 461 | 9 | 0 |
| discard_off | 15.45 | 0.00 | -6.43 | 71 | 18.85 | 3.25 | 476 | 314915 | 13 | 450 | 191 | 0 |
| tex_tiny | 21.09 | 0.01 | -0.79 | 96 | 24.80 | 3.56 | 667 | 376335 | 18 | 5 | 0 | 0 |
| tex_lod_bias | 21.59 | 0.02 | -0.29 | 99 | 25.41 | 3.67 | 667 | 376335 | 18 | 473 | 0 | 0 |
| depth_store | 22.10 | 0.06 | 0.22 | 101 | 25.92 | 3.67 | 667 | 376335 | 18 | 473 | 0 | 32640 |
| no_point_lights | 21.93 | 0.11 | 0.05 | 100 | 25.75 | 3.66 | 667 | 376335 | 18 | 473 | 0 | 0 |
| no_point_lights_unlit | 18.28 | 0.03 | -3.60 | 84 | 21.72 | 3.28 | 667 | 376335 | 18 | 85 | 0 | 0 |
| flat_no_blend | 13.25 | 0.02 | -8.63 | 61 | 16.45 | 3.03 | 658 | 374878 | 15 | 0 | 9 | 0 |
| pl_framewide | 21.93 | 0.00 | 0.05 | 100 | 25.75 | 3.66 | 667 | 376335 | 18 | 473 | 0 | 0 |
| terrain_rowmajor | 22.51 | 0.03 | 0.63 | 103 | 26.36 | 3.66 | 667 | 376335 | 18 | 473 | 0 | 0 |
| mesh_lod_off | 23.12 | 0.09 | 1.24 | 106 | 26.44 | 3.17 | 667 | 429959 | 18 | 473 | 0 | 0 |
| baseline_end | 21.89 | 0.00 | 0.01 | 100 | 25.61 | 3.56 | 667 | 376335 | 18 | 473 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.06 ms (5%)
- fragment shading (baseline - flat_frag): 8.53 ms (39%); vertex + raster + HSR floor 13.35 ms
- pixel-proportional work from the 1/4-area viewport: 4.82 ms (22%), rest 17.06 ms
- vertex-bound floor (flat_half_res - clear_only): 12.07 ms
- terrain: +5.33 ms (+24%) [terrain_off]
- full-detail statics: +6.99 ms (+32%) [statics_off]
- actors: +0.58 ms (+3%) [actors_off]
- object LOD: +2.63 ms (+12%) [lod_off]
- tree LOD cards: +0.75 ms (+3%) [treelod_off]
- grass: +0.02 ms (+0%) [grass_off]
- water: +0.03 ms (+0%) [water_off]
- sky + clouds: +2.03 ms (+9%) [sky_off]
- blended (effects): +0.08 ms (+0%) [blended_off]
- all alpha-tested draws: +6.43 ms (+29%) [discard_off]
- discard instruction (vs opaque): +5.07 ms (+23%) [no_discard]
- lighting/fog/grade in lit fragment programs: +3.61 ms (+17%) [unlit_frag]
- normal mapping: +0.66 ms (+3%) [no_normalmap]
- specular: +0.06 ms (+0%) [no_specular]
- terrain layers 2-5: +1.58 ms (+7%) [terrain_1layer]
- texture fetch bandwidth: +0.79 ms (+4%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.29 ms (+1%) [tex_lod_bias]
- point lights (T-P3): -0.05 ms (-0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +3.60 ms (+16%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +8.63 ms (+39%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.05 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.63 ms saved (+3%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +1.24 ms saved (+6%) [mesh_lod_off]
- run-1 timing method vs clean: 29.66 vs 21.88 ms (+7.78 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.01 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## meadow_grass

Pose [14336, -22528, -3280] yaw 0.0 pitch -8.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 76325/81920 KB, main 23696/32768 KB; textures 545 (no mips 0, in main 39), meshes in main 41.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 21.41 | 0.01 | 0.00 | 100 | 27.00 | 5.39 | 1060 | 295518 | 22 | 414 | 0 | 0 |
| baseline_run1 | 27.77 | 0.05 | 6.35 | 130 | 33.35 | 5.42 | 1060 | 295518 | 22 | 414 | 0 | 0 |
| clear_only | 1.06 | 0.00 | -20.35 | 5 | 4.14 | 2.93 | 0 | 0 | 2 | 0 | 1060 | 0 |
| flat_frag | 12.36 | 0.04 | -9.05 | 58 | 17.31 | 4.78 | 1060 | 295518 | 20 | 0 | 0 | 0 |
| half_res_viewport | 16.05 | 0.01 | -5.36 | 75 | 21.75 | 5.55 | 1060 | 295518 | 22 | 414 | 0 | 0 |
| flat_half_res | 11.52 | 0.01 | -9.89 | 54 | 16.45 | 4.78 | 1060 | 295518 | 20 | 0 | 0 | 0 |
| no_discard | 15.97 | 0.01 | -5.44 | 75 | 21.64 | 5.49 | 1060 | 295518 | 22 | 414 | 0 | 0 |
| unlit_frag | 16.85 | 0.01 | -4.57 | 79 | 22.17 | 5.16 | 1060 | 295518 | 22 | 140 | 0 | 0 |
| no_normalmap | 19.77 | 0.02 | -1.64 | 92 | 25.34 | 5.38 | 1060 | 295518 | 20 | 353 | 0 | 0 |
| no_specular | 20.86 | 0.05 | -0.55 | 97 | 26.60 | 5.58 | 1060 | 295518 | 21 | 414 | 0 | 0 |
| terrain_1layer | 19.21 | 0.04 | -2.21 | 90 | 24.75 | 5.37 | 1060 | 295518 | 22 | 210 | 0 | 0 |
| terrain_off | 18.48 | 0.02 | -2.94 | 86 | 23.84 | 5.17 | 939 | 233566 | 21 | 198 | 121 | 0 |
| statics_off | 13.93 | 0.04 | -7.49 | 65 | 17.80 | 3.73 | 212 | 188842 | 18 | 270 | 848 | 0 |
| occlusion_off | 21.44 | 0.02 | 0.03 | 100 | 26.97 | 5.38 | 1060 | 295518 | 22 | 414 | 0 | 0 |
| actors_off | 20.97 | 0.06 | -0.44 | 98 | 26.55 | 5.42 | 1035 | 276185 | 18 | 392 | 25 | 0 |
| lod_off | 18.91 | 0.01 | -2.50 | 88 | 24.55 | 5.49 | 1044 | 202750 | 21 | 396 | 16 | 0 |
| treelod_off | 20.83 | 0.00 | -0.59 | 97 | 26.46 | 5.46 | 1035 | 291800 | 21 | 413 | 25 | 0 |
| grass_off | 19.92 | 0.08 | -1.50 | 93 | 25.58 | 5.51 | 1048 | 287132 | 21 | 411 | 12 | 0 |
| water_off | 21.40 | 0.04 | -0.02 | 100 | 27.09 | 5.51 | 1053 | 294894 | 19 | 413 | 7 | 0 |
| sky_off | 20.05 | 0.01 | -1.36 | 94 | 25.73 | 5.56 | 1059 | 294174 | 21 | 412 | 1 | 0 |
| blended_off | 21.33 | 0.01 | -0.08 | 100 | 27.01 | 5.49 | 1048 | 293540 | 17 | 397 | 12 | 0 |
| discard_off | 14.82 | 0.01 | -6.59 | 69 | 19.80 | 4.81 | 736 | 242262 | 17 | 368 | 324 | 0 |
| tex_tiny | 20.27 | 0.05 | -1.14 | 95 | 25.93 | 5.50 | 1060 | 295518 | 22 | 5 | 0 | 0 |
| tex_lod_bias | 20.87 | 0.07 | -0.55 | 97 | 26.55 | 5.54 | 1060 | 295518 | 22 | 414 | 0 | 0 |
| depth_store | 21.66 | 0.02 | 0.25 | 101 | 27.36 | 5.55 | 1060 | 295518 | 22 | 414 | 0 | 32640 |
| no_point_lights | 21.46 | 0.01 | 0.05 | 100 | 27.17 | 5.54 | 1060 | 295518 | 22 | 414 | 0 | 0 |
| no_point_lights_unlit | 16.83 | 0.01 | -4.58 | 79 | 22.15 | 5.17 | 1060 | 295518 | 22 | 140 | 0 | 0 |
| flat_no_blend | 12.27 | 0.01 | -9.14 | 57 | 17.16 | 4.77 | 1048 | 293540 | 17 | 0 | 12 | 0 |
| pl_framewide | 21.43 | 0.02 | 0.02 | 100 | 27.15 | 5.54 | 1060 | 295518 | 22 | 414 | 0 | 0 |
| terrain_rowmajor | 21.83 | 0.07 | 0.42 | 102 | 27.54 | 5.53 | 1060 | 295518 | 22 | 414 | 0 | 0 |
| mesh_lod_off | 24.29 | 0.07 | 2.88 | 113 | 28.86 | 4.41 | 1064 | 426209 | 22 | 415 | 0 | 0 |
| baseline_end | 21.46 | 0.04 | 0.04 | 100 | 27.01 | 5.40 | 1060 | 295518 | 22 | 414 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.06 ms (5%)
- fragment shading (baseline - flat_frag): 9.05 ms (42%); vertex + raster + HSR floor 12.36 ms
- pixel-proportional work from the 1/4-area viewport: 7.15 ms (33%), rest 14.27 ms
- vertex-bound floor (flat_half_res - clear_only): 10.46 ms
- terrain: +2.94 ms (+14%) [terrain_off]
- full-detail statics: +7.49 ms (+35%) [statics_off]
- actors: +0.44 ms (+2%) [actors_off]
- object LOD: +2.50 ms (+12%) [lod_off]
- tree LOD cards: +0.59 ms (+3%) [treelod_off]
- grass: +1.50 ms (+7%) [grass_off]
- water: +0.02 ms (+0%) [water_off]
- sky + clouds: +1.36 ms (+6%) [sky_off]
- blended (effects): +0.08 ms (+0%) [blended_off]
- all alpha-tested draws: +6.59 ms (+31%) [discard_off]
- discard instruction (vs opaque): +5.44 ms (+25%) [no_discard]
- lighting/fog/grade in lit fragment programs: +4.57 ms (+21%) [unlit_frag]
- normal mapping: +1.64 ms (+8%) [no_normalmap]
- specular: +0.55 ms (+3%) [no_specular]
- terrain layers 2-5: +2.21 ms (+10%) [terrain_1layer]
- texture fetch bandwidth: +1.14 ms (+5%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.55 ms (+3%) [tex_lod_bias]
- point lights (T-P3): -0.05 ms (-0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +4.58 ms (+21%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +9.14 ms (+43%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.02 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.42 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +2.88 ms saved (+13%) [mesh_lod_off]
- run-1 timing method vs clean: 27.77 vs 21.41 ms (+6.35 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): +0.04 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_overlook

Pose [17500, -53500, 4600] yaw 30.0 pitch -15.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 77487/81920 KB, main 24503/32768 KB; textures 580 (no mips 0, in main 39), meshes in main 42.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 24.20 | 0.00 | 0.00 | 100 | 30.47 | 6.12 | 1201 | 402467 | 22 | 376 | 0 | 0 |
| baseline_run1 | 26.98 | 0.00 | 2.78 | 112 | 33.38 | 6.22 | 1201 | 402467 | 22 | 376 | 0 | 0 |
| clear_only | 1.05 | 0.00 | -23.14 | 4 | 4.66 | 3.45 | 0 | 0 | 2 | 0 | 1201 | 0 |
| flat_frag | 15.55 | 0.01 | -8.65 | 64 | 21.23 | 5.52 | 1201 | 402467 | 22 | 0 | 0 | 0 |
| half_res_viewport | 19.99 | 0.22 | -4.21 | 83 | 26.46 | 6.33 | 1201 | 402467 | 22 | 376 | 0 | 0 |
| flat_half_res | 15.17 | 0.00 | -9.03 | 63 | 20.87 | 5.53 | 1201 | 402467 | 22 | 0 | 0 | 0 |
| no_discard | 18.80 | 0.02 | -5.39 | 78 | 25.16 | 6.23 | 1201 | 402467 | 22 | 376 | 0 | 0 |
| unlit_frag | 19.22 | 0.00 | -4.98 | 79 | 25.34 | 5.94 | 1201 | 402467 | 22 | 127 | 0 | 0 |
| no_normalmap | 22.30 | 0.01 | -1.89 | 92 | 28.58 | 6.13 | 1201 | 402467 | 20 | 329 | 0 | 0 |
| no_specular | 23.65 | 0.01 | -0.55 | 98 | 30.04 | 6.26 | 1201 | 402467 | 21 | 376 | 0 | 0 |
| terrain_1layer | 21.82 | 0.02 | -2.37 | 90 | 28.13 | 6.15 | 1201 | 402467 | 22 | 186 | 0 | 0 |
| terrain_off | 21.31 | 0.01 | -2.88 | 88 | 27.34 | 5.88 | 1074 | 337443 | 21 | 169 | 127 | 0 |
| statics_off | 14.43 | 0.00 | -9.77 | 60 | 18.95 | 4.36 | 264 | 244075 | 18 | 263 | 937 | 0 |
| occlusion_off | 24.18 | 0.05 | -0.02 | 100 | 30.45 | 6.11 | 1201 | 402467 | 22 | 376 | 0 | 0 |
| actors_off | 23.53 | 0.01 | -0.67 | 97 | 29.99 | 6.29 | 1178 | 387364 | 18 | 355 | 23 | 0 |
| lod_off | 20.31 | 0.01 | -3.89 | 84 | 26.68 | 6.23 | 1176 | 247671 | 21 | 352 | 25 | 0 |
| treelod_off | 22.73 | 0.04 | -1.47 | 94 | 29.01 | 6.15 | 1134 | 397385 | 21 | 375 | 67 | 0 |
| grass_off | 24.19 | 0.02 | -0.01 | 100 | 30.68 | 6.32 | 1199 | 402413 | 21 | 374 | 2 | 0 |
| water_off | 24.00 | 0.03 | -0.20 | 99 | 30.43 | 6.27 | 1188 | 401373 | 19 | 375 | 13 | 0 |
| sky_off | 23.50 | 0.05 | -0.70 | 97 | 29.97 | 6.31 | 1200 | 401123 | 21 | 374 | 1 | 0 |
| blended_off | 23.98 | 0.01 | -0.21 | 99 | 30.38 | 6.25 | 1189 | 399787 | 18 | 362 | 12 | 0 |
| discard_off | 16.66 | 0.01 | -7.53 | 69 | 22.13 | 5.32 | 729 | 323886 | 16 | 334 | 472 | 0 |
| tex_tiny | 22.90 | 0.02 | -1.29 | 95 | 29.34 | 6.26 | 1201 | 402467 | 22 | 5 | 0 | 0 |
| tex_lod_bias | 23.23 | 0.02 | -0.97 | 96 | 29.67 | 6.29 | 1201 | 402467 | 22 | 376 | 0 | 0 |
| depth_store | 24.44 | 0.04 | 0.24 | 101 | 30.91 | 6.33 | 1201 | 402467 | 22 | 376 | 0 | 32640 |
| no_point_lights | 24.19 | 0.00 | -0.01 | 100 | 30.68 | 6.34 | 1201 | 402467 | 22 | 376 | 0 | 0 |
| no_point_lights_unlit | 19.22 | 0.01 | -4.97 | 79 | 25.34 | 5.97 | 1201 | 402467 | 22 | 127 | 0 | 0 |
| flat_no_blend | 15.38 | 0.01 | -8.82 | 64 | 21.08 | 5.56 | 1189 | 399787 | 18 | 0 | 12 | 0 |
| pl_framewide | 24.20 | 0.03 | 0.01 | 100 | 30.68 | 6.32 | 1201 | 402467 | 22 | 376 | 0 | 0 |
| terrain_rowmajor | 24.57 | 0.03 | 0.37 | 102 | 31.16 | 6.42 | 1201 | 402467 | 22 | 376 | 0 | 0 |
| mesh_lod_off | 28.32 | 0.01 | 4.13 | 117 | 33.50 | 5.03 | 1203 | 571216 | 22 | 376 | 0 | 0 |
| baseline_end | 24.19 | 0.02 | -0.01 | 100 | 30.54 | 6.21 | 1201 | 402467 | 22 | 376 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (4%)
- fragment shading (baseline - flat_frag): 8.65 ms (36%); vertex + raster + HSR floor 15.55 ms
- pixel-proportional work from the 1/4-area viewport: 5.61 ms (23%), rest 18.59 ms
- vertex-bound floor (flat_half_res - clear_only): 14.12 ms
- terrain: +2.88 ms (+12%) [terrain_off]
- full-detail statics: +9.77 ms (+40%) [statics_off]
- actors: +0.67 ms (+3%) [actors_off]
- object LOD: +3.89 ms (+16%) [lod_off]
- tree LOD cards: +1.47 ms (+6%) [treelod_off]
- grass: +0.01 ms (+0%) [grass_off]
- water: +0.20 ms (+1%) [water_off]
- sky + clouds: +0.70 ms (+3%) [sky_off]
- blended (effects): +0.21 ms (+1%) [blended_off]
- all alpha-tested draws: +7.53 ms (+31%) [discard_off]
- discard instruction (vs opaque): +5.39 ms (+22%) [no_discard]
- lighting/fog/grade in lit fragment programs: +4.98 ms (+21%) [unlit_frag]
- normal mapping: +1.89 ms (+8%) [no_normalmap]
- specular: +0.55 ms (+2%) [no_specular]
- terrain layers 2-5: +2.37 ms (+10%) [terrain_1layer]
- texture fetch bandwidth: +1.29 ms (+5%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.97 ms (+4%) [tex_lod_bias]
- point lights (T-P3): +0.01 ms (+0%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +4.97 ms (+21%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +8.82 ms (+36%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.01 ms saved (+0%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.37 ms saved (+2%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +4.13 ms saved (+17%) [mesh_lod_off]
- run-1 timing method vs clean: 26.98 vs 24.20 ms (+2.78 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.01 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## riverwood_inn

Pose [-285, -168, 118] yaw -60.0 pitch -5.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 76539/81920 KB, main 22736/32768 KB; textures 645 (no mips 0, in main 46), meshes in main 26.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 16.60 | 0.04 | 0.00 | 100 | 19.39 | 2.65 | 438 | 99352 | 26 | 216 | 0 | 0 |
| baseline_run1 | 30.57 | 0.06 | 13.97 | 184 | 33.36 | 2.64 | 438 | 99352 | 26 | 216 | 0 | 0 |
| clear_only | 1.05 | 0.00 | -15.55 | 6 | 2.68 | 1.47 | 0 | 0 | 2 | 0 | 438 | 0 |
| flat_frag | 7.27 | 0.00 | -9.33 | 44 | 9.80 | 2.39 | 438 | 99352 | 26 | 0 | 0 | 0 |
| half_res_viewport | 11.23 | 0.00 | -5.37 | 68 | 14.06 | 2.69 | 438 | 99352 | 26 | 216 | 0 | 0 |
| flat_half_res | 6.89 | 0.01 | -9.70 | 42 | 9.43 | 2.40 | 438 | 99352 | 26 | 0 | 0 | 0 |
| no_discard | 12.62 | 0.01 | -3.97 | 76 | 15.47 | 2.69 | 438 | 99352 | 26 | 216 | 0 | 0 |
| unlit_frag | 8.64 | 0.00 | -7.95 | 52 | 11.37 | 2.58 | 438 | 99352 | 26 | 125 | 0 | 0 |
| no_normalmap | 9.21 | 0.01 | -7.39 | 56 | 11.96 | 2.60 | 438 | 99352 | 25 | 125 | 0 | 0 |
| no_specular | 16.47 | 0.05 | -0.12 | 99 | 19.31 | 2.69 | 438 | 99352 | 25 | 216 | 0 | 0 |
| terrain_1layer | 16.58 | 0.02 | -0.02 | 100 | 19.44 | 2.71 | 438 | 99352 | 26 | 216 | 0 | 0 |
| terrain_off | 16.59 | 0.00 | -0.00 | 100 | 19.43 | 2.69 | 438 | 99352 | 26 | 216 | 0 | 0 |
| statics_off | 7.25 | 0.01 | -9.35 | 44 | 9.20 | 1.79 | 77 | 34344 | 18 | 60 | 361 | 0 |
| occlusion_off | 16.58 | 0.02 | -0.01 | 100 | 19.39 | 2.66 | 438 | 99352 | 26 | 216 | 0 | 0 |
| actors_off | 15.24 | 0.06 | -1.36 | 92 | 17.85 | 2.47 | 378 | 66240 | 20 | 170 | 60 | 0 |
| lod_off | 16.58 | 0.00 | -0.01 | 100 | 19.44 | 2.71 | 438 | 99352 | 26 | 216 | 0 | 0 |
| treelod_off | 16.57 | 0.00 | -0.02 | 100 | 19.45 | 2.72 | 438 | 99352 | 26 | 216 | 0 | 0 |
| grass_off | 16.59 | 0.04 | -0.01 | 100 | 19.46 | 2.70 | 438 | 99352 | 26 | 216 | 0 | 0 |
| water_off | 16.57 | 0.02 | -0.02 | 100 | 19.43 | 2.71 | 438 | 99352 | 26 | 216 | 0 | 0 |
| sky_off | 16.58 | 0.03 | -0.02 | 100 | 19.44 | 2.70 | 438 | 99352 | 26 | 216 | 0 | 0 |
| blended_off | 15.50 | 0.02 | -1.09 | 93 | 18.23 | 2.55 | 401 | 94256 | 12 | 177 | 37 | 0 |
| discard_off | 14.71 | 0.00 | -1.89 | 89 | 17.44 | 2.57 | 393 | 87380 | 21 | 199 | 45 | 0 |
| tex_tiny | 16.19 | 0.01 | -0.41 | 98 | 19.01 | 2.67 | 438 | 99352 | 26 | 2 | 0 | 0 |
| tex_lod_bias | 16.57 | 0.02 | -0.03 | 100 | 19.41 | 2.70 | 438 | 99352 | 26 | 216 | 0 | 0 |
| depth_store | 16.76 | 0.00 | 0.16 | 101 | 19.61 | 2.70 | 438 | 99352 | 26 | 216 | 0 | 32640 |
| no_point_lights | 11.67 | 0.01 | -4.92 | 70 | 14.29 | 2.45 | 438 | 99352 | 24 | 186 | 0 | 0 |
| no_point_lights_unlit | 7.01 | 0.01 | -9.59 | 42 | 9.45 | 2.28 | 438 | 99352 | 24 | 109 | 0 | 0 |
| flat_no_blend | 6.78 | 0.02 | -9.82 | 41 | 9.20 | 2.29 | 401 | 94256 | 12 | 0 | 37 | 0 |
| pl_framewide | 16.85 | 0.01 | 0.26 | 102 | 19.41 | 2.41 | 438 | 99352 | 23 | 184 | 0 | 0 |
| terrain_rowmajor | 16.60 | 0.03 | 0.01 | 100 | 19.47 | 2.71 | 438 | 99352 | 26 | 216 | 0 | 0 |
| mesh_lod_off | 17.77 | 0.00 | 1.17 | 107 | 20.10 | 2.17 | 438 | 152840 | 26 | 216 | 0 | 0 |
| baseline_end | 16.57 | 0.03 | -0.02 | 100 | 19.37 | 2.66 | 438 | 99352 | 26 | 216 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fixed floor (scene + clear + overlay, no world): 1.05 ms (6%)
- fragment shading (baseline - flat_frag): 9.33 ms (56%); vertex + raster + HSR floor 7.27 ms
- pixel-proportional work from the 1/4-area viewport: 7.16 ms (43%), rest 9.44 ms
- vertex-bound floor (flat_half_res - clear_only): 5.84 ms
- terrain: +0.00 ms (+0%) [terrain_off]
- full-detail statics: +9.35 ms (+56%) [statics_off]
- actors: +1.36 ms (+8%) [actors_off]
- object LOD: +0.01 ms (+0%) [lod_off]
- tree LOD cards: +0.02 ms (+0%) [treelod_off]
- grass: +0.01 ms (+0%) [grass_off]
- water: +0.02 ms (+0%) [water_off]
- sky + clouds: +0.02 ms (+0%) [sky_off]
- blended (effects): +1.09 ms (+7%) [blended_off]
- all alpha-tested draws: +1.89 ms (+11%) [discard_off]
- discard instruction (vs opaque): +3.97 ms (+24%) [no_discard]
- lighting/fog/grade in lit fragment programs: +7.95 ms (+48%) [unlit_frag]
- normal mapping: +7.39 ms (+44%) [no_normalmap]
- specular: +0.12 ms (+1%) [no_specular]
- terrain layers 2-5: +0.02 ms (+0%) [terrain_1layer]
- texture fetch bandwidth: +0.41 ms (+2%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.03 ms (+0%) [tex_lod_bias]
- point lights (T-P3): +4.92 ms (+30%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +9.59 ms (+58%) [no_point_lights_unlit]
- fragment shading + blended draws (T-P3): +9.82 ms (+59%) [flat_no_blend]
- E6 per-draw point-light variants (pre-E6 frame-wide minus E6): +0.26 ms saved (+2%) [pl_framewide]
- E6 terrain band index order (row-major minus band): +0.01 ms saved (+0%) [terrain_rowmajor]
- E6 per-mesh LOD (full detail minus LOD): +1.17 ms saved (+7%) [mesh_lod_off]
- run-1 timing method vs clean: 30.57 vs 16.60 ms (+13.97 ms; positive = run-1 numbers included display waits)
- drift (baseline_end - baseline): -0.02 ms
- partial-render probe: baseline 0 words changed, depth_store (positive control) 32640 (control > 0 and baseline 0 = no parameter-buffer partial render)

## Summary

| pose | baseline ms | floor ms | fragment ms | pixel-proportional ms |
|---|---:|---:|---:|---:|
| riverwood_bridge | 27.86 | 1.06 | 9.23 | 8.01 |
| whiterun_vista | 21.88 | 1.06 | 8.53 | 4.82 |
| meadow_grass | 21.41 | 1.06 | 9.05 | 7.15 |
| riverwood_overlook | 24.20 | 1.05 | 8.65 | 5.61 |
| riverwood_inn | 16.60 | 1.05 | 9.33 | 7.16 |
