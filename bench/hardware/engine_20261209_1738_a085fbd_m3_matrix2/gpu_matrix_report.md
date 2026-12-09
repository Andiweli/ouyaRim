# GPU attribution matrix

Label: **HARDWARE**; build a085fbd; 108 rows.

Samples per row 16, warm-up 6 frames, passes 2, run time 119.8 s.

GPU time = sampled frame, sceGxmEndScene -> fragment done, median per row, then median over passes (`clean` timing: vblank 0, display queue drained, GPU idle at scene start). Scene = sceGxmBeginScene -> done (includes vertex work overlapped with CPU submission). Spread = max - min over passes.


## approach_peak

Pose [21500, -45000, 450] yaw 62.0 pitch -5.0 hour 12.0, settled at frame 221. GPU memory: CDRAM 69210/94208 KB, main 9844/32768 KB; textures 436 (no mips 0, in main 0), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 22.53 | 0.48 | 0.00 | 100 | 27.00 | 4.27 | 523 | 327308 | 147 | 374 | 0 | 0 |
| flat_frag | 14.05 | 0.57 | -8.48 | 62 | 19.39 | 5.15 | 734 | 327308 | 44 | 4 | 0 | 0 |
| terrain_off | 21.87 | 0.65 | -0.67 | 97 | 27.37 | 5.31 | 485 | 307852 | 146 | 284 | 38 | 0 |
| statics_off | 17.53 | 0.17 | -5.00 | 78 | 21.55 | 3.83 | 201 | 210009 | 28 | 227 | 533 | 0 |
| occlusion_off | 22.52 | 0.47 | -0.02 | 100 | 26.89 | 4.17 | 523 | 327308 | 147 | 374 | 0 | 0 |
| water_off | 22.31 | 0.47 | -0.22 | 99 | 27.91 | 5.41 | 508 | 326044 | 146 | 373 | 15 | 0 |
| sky_off | 22.21 | 0.53 | -0.32 | 99 | 27.85 | 5.46 | 510 | 325501 | 145 | 369 | 1 | 0 |
| blended_off | 22.20 | 0.49 | -0.34 | 99 | 27.71 | 5.32 | 493 | 322894 | 137 | 331 | 30 | 0 |
| discard_off | 14.34 | 0.40 | -8.19 | 64 | 19.15 | 4.63 | 353 | 264369 | 82 | 298 | 258 | 0 |
| tex_tiny | 21.52 | 0.48 | -1.01 | 96 | 27.05 | 5.35 | 523 | 327308 | 147 | 5 | 0 | 0 |
| tex_lod_bias | 22.06 | 0.54 | -0.48 | 98 | 27.74 | 5.49 | 523 | 327308 | 147 | 374 | 0 | 0 |
| no_point_lights | 21.48 | 0.61 | -1.06 | 95 | 26.85 | 5.17 | 523 | 327308 | 146 | 362 | 0 | 0 |
| no_point_lights_unlit | 16.29 | 0.59 | -6.25 | 72 | 21.66 | 5.19 | 734 | 327308 | 43 | 208 | 0 | 0 |
| mesh_lod_off | 25.89 | 0.04 | 3.35 | 115 | 31.14 | 5.04 | 569 | 473427 | 126 | 374 | 0 | 0 |
| nm_lod_250 | 22.14 | 0.54 | -0.39 | 98 | 26.52 | 4.18 | 524 | 327308 | 156 | 364 | 0 | 0 |
| meshlod_8 | 21.82 | 0.01 | -0.72 | 97 | 26.13 | 4.13 | 497 | 289811 | 151 | 374 | 0 | 0 |
| meshlod_16 | 21.31 | 0.02 | -1.22 | 95 | 25.61 | 4.13 | 491 | 272006 | 151 | 374 | 0 | 0 |
| baseline_end | 22.29 | 0.02 | -0.25 | 99 | 26.70 | 4.20 | 516 | 305639 | 144 | 374 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fragment shading (baseline - flat_frag): 8.48 ms (38%); vertex + raster + HSR floor 14.05 ms
- terrain: +0.67 ms (+3%) [terrain_off]
- full-detail statics: +5.00 ms (+22%) [statics_off]
- water: +0.22 ms (+1%) [water_off]
- sky + clouds: +0.32 ms (+1%) [sky_off]
- blended (effects): +0.34 ms (+1%) [blended_off]
- all alpha-tested draws: +8.19 ms (+36%) [discard_off]
- texture fetch bandwidth: +1.01 ms (+4%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.48 ms (+2%) [tex_lod_bias]
- point lights (T-P3): +1.06 ms (+5%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +6.25 ms (+28%) [no_point_lights_unlit]
- E6 per-mesh LOD (full detail minus LOD): +3.35 ms saved (+15%) [mesh_lod_off]
- drift (baseline_end - baseline): -0.25 ms

## bridge

Pose [21600, -45600, -3] yaw 20.0 pitch 0.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 72860/94208 KB, main 9844/32768 KB; textures 444 (no mips 0, in main 0), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 22.72 | 0.18 | 0.00 | 100 | 28.31 | 5.42 | 647 | 333209 | 188 | 433 | 0 | 0 |
| flat_frag | 14.78 | 0.18 | -7.94 | 65 | 21.87 | 6.91 | 983 | 333209 | 57 | 8 | 0 | 0 |
| terrain_off | 22.04 | 0.14 | -0.69 | 97 | 29.22 | 7.00 | 605 | 311705 | 187 | 320 | 42 | 0 |
| statics_off | 17.15 | 0.02 | -5.58 | 75 | 22.26 | 4.91 | 205 | 194542 | 34 | 250 | 778 | 0 |
| occlusion_off | 22.75 | 0.20 | 0.03 | 100 | 28.36 | 5.43 | 647 | 333209 | 188 | 433 | 0 | 0 |
| water_off | 22.61 | 0.21 | -0.11 | 99 | 29.96 | 7.18 | 633 | 331097 | 187 | 432 | 14 | 0 |
| sky_off | 22.14 | 0.12 | -0.58 | 97 | 29.50 | 7.19 | 634 | 331402 | 186 | 428 | 1 | 0 |
| blended_off | 21.98 | 0.20 | -0.74 | 97 | 29.02 | 6.84 | 584 | 317948 | 165 | 346 | 63 | 0 |
| discard_off | 14.94 | 0.07 | -7.79 | 66 | 21.22 | 6.11 | 434 | 254248 | 104 | 348 | 357 | 0 |
| tex_tiny | 21.96 | 0.14 | -0.76 | 97 | 29.26 | 7.11 | 647 | 333209 | 188 | 5 | 0 | 0 |
| tex_lod_bias | 22.50 | 0.24 | -0.22 | 99 | 30.03 | 7.35 | 647 | 333209 | 188 | 433 | 0 | 0 |
| no_point_lights | 20.97 | 0.22 | -1.75 | 92 | 27.99 | 6.83 | 647 | 333209 | 186 | 421 | 0 | 0 |
| no_point_lights_unlit | 16.70 | 0.12 | -6.02 | 73 | 23.91 | 7.00 | 983 | 333209 | 58 | 255 | 0 | 0 |
| mesh_lod_off | 26.68 | 0.00 | 3.95 | 117 | 33.59 | 6.73 | 721 | 519014 | 171 | 433 | 0 | 0 |
| nm_lod_250 | 22.48 | 0.28 | -0.24 | 99 | 28.12 | 5.44 | 647 | 333209 | 192 | 429 | 0 | 0 |
| meshlod_8 | 22.29 | 0.04 | -0.43 | 98 | 27.88 | 5.42 | 627 | 308684 | 188 | 433 | 0 | 0 |
| meshlod_16 | 21.55 | 0.00 | -1.17 | 95 | 27.12 | 5.37 | 621 | 282190 | 186 | 433 | 0 | 0 |
| baseline_end | 22.66 | 0.08 | -0.06 | 100 | 28.27 | 5.43 | 648 | 327739 | 184 | 433 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fragment shading (baseline - flat_frag): 7.94 ms (35%); vertex + raster + HSR floor 14.78 ms
- terrain: +0.69 ms (+3%) [terrain_off]
- full-detail statics: +5.58 ms (+25%) [statics_off]
- water: +0.11 ms (+1%) [water_off]
- sky + clouds: +0.58 ms (+3%) [sky_off]
- blended (effects): +0.74 ms (+3%) [blended_off]
- all alpha-tested draws: +7.79 ms (+34%) [discard_off]
- texture fetch bandwidth: +0.76 ms (+3%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.22 ms (+1%) [tex_lod_bias]
- point lights (T-P3): +1.75 ms (+8%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +6.02 ms (+27%) [no_point_lights_unlit]
- E6 per-mesh LOD (full detail minus LOD): +3.95 ms saved (+17%) [mesh_lod_off]
- drift (baseline_end - baseline): -0.06 ms

## city

Pose [24500, -7200, -3000] yaw 30.0 pitch -5.0 hour 12.0, settled at frame 427. GPU memory: CDRAM 91707/94208 KB, main 9844/32768 KB; textures 613 (no mips 0, in main 0), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 24.97 | 0.23 | 0.00 | 100 | 30.06 | 4.90 | 666 | 346411 | 144 | 460 | 0 | 0 |
| flat_frag | 17.17 | 0.20 | -7.80 | 69 | 22.89 | 5.53 | 797 | 346411 | 57 | 2 | 0 | 0 |
| terrain_off | 24.57 | 0.23 | -0.40 | 98 | 30.86 | 6.11 | 637 | 331563 | 143 | 399 | 29 | 0 |
| statics_off | 22.13 | 0.00 | -2.84 | 89 | 26.62 | 4.28 | 271 | 187843 | 50 | 274 | 526 | 0 |
| occlusion_off | 24.96 | 0.25 | -0.01 | 100 | 30.03 | 4.85 | 666 | 346411 | 144 | 460 | 0 | 0 |
| water_off | 23.93 | 0.24 | -1.04 | 96 | 30.23 | 6.13 | 649 | 344836 | 141 | 459 | 17 | 0 |
| sky_off | 24.41 | 0.20 | -0.56 | 98 | 30.78 | 6.18 | 653 | 344604 | 142 | 455 | 1 | 0 |
| blended_off | 23.37 | 0.22 | -1.60 | 94 | 29.21 | 5.67 | 569 | 326203 | 112 | 340 | 97 | 0 |
| discard_off | 18.16 | 0.16 | -6.81 | 73 | 23.79 | 5.45 | 511 | 286178 | 88 | 391 | 213 | 0 |
| tex_tiny | 24.61 | 0.20 | -0.36 | 99 | 30.81 | 6.02 | 666 | 346411 | 144 | 5 | 0 | 0 |
| tex_lod_bias | 24.90 | 0.20 | -0.07 | 100 | 31.30 | 6.23 | 666 | 346411 | 144 | 460 | 0 | 0 |
| no_point_lights | 23.23 | 0.04 | -1.74 | 93 | 29.32 | 5.89 | 666 | 346411 | 140 | 442 | 0 | 0 |
| no_point_lights_unlit | 18.64 | 0.00 | -6.33 | 75 | 24.54 | 5.70 | 797 | 346411 | 64 | 292 | 0 | 0 |
| mesh_lod_off | 27.03 | 0.01 | 2.06 | 108 | 33.15 | 5.93 | 704 | 458517 | 126 | 460 | 0 | 0 |
| nm_lod_250 | 23.93 | 0.20 | -1.04 | 96 | 28.96 | 4.84 | 664 | 346411 | 148 | 446 | 0 | 0 |
| meshlod_8 | 24.66 | 0.04 | -0.31 | 99 | 29.73 | 4.89 | 662 | 323114 | 144 | 460 | 0 | 0 |
| meshlod_16 | 24.22 | 0.01 | -0.75 | 97 | 29.36 | 4.94 | 659 | 307504 | 142 | 459 | 0 | 0 |
| baseline_end | 24.88 | 0.02 | -0.09 | 100 | 29.93 | 4.89 | 662 | 337404 | 144 | 460 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fragment shading (baseline - flat_frag): 7.80 ms (31%); vertex + raster + HSR floor 17.17 ms
- terrain: +0.40 ms (+2%) [terrain_off]
- full-detail statics: +2.84 ms (+11%) [statics_off]
- water: +1.04 ms (+4%) [water_off]
- sky + clouds: +0.56 ms (+2%) [sky_off]
- blended (effects): +1.60 ms (+6%) [blended_off]
- all alpha-tested draws: +6.81 ms (+27%) [discard_off]
- texture fetch bandwidth: +0.36 ms (+1%) [tex_tiny]
- fine mips (coarse LOD bias saves): +0.07 ms (+0%) [tex_lod_bias]
- point lights (T-P3): +1.74 ms (+7%) [no_point_lights]
- point lights + lighting/fog/grade (T-P3): +6.33 ms (+25%) [no_point_lights_unlit]
- E6 per-mesh LOD (full detail minus LOD): +2.06 ms saved (+8%) [mesh_lod_off]
- drift (baseline_end - baseline): -0.09 ms

## Summary

| pose | baseline ms | floor ms | fragment ms | pixel-proportional ms |
|---|---:|---:|---:|---:|
| approach_peak | 22.53 | - | 8.48 | - |
| bridge | 22.72 | - | 7.94 | - |
| city | 24.97 | - | 7.80 | - |
