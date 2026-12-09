# GPU attribution matrix

Label: **HARDWARE**; build 123f60d; 72 rows.

Samples per row 16, warm-up 6 frames, passes 2, run time 105.4 s.

GPU time = sampled frame, sceGxmEndScene -> fragment done, median per row, then median over passes (`clean` timing: vblank 0, display queue drained, GPU idle at scene start). Scene = sceGxmBeginScene -> done (includes vertex work overlapped with CPU submission). Spread = max - min over passes.


## approach_peak

Pose [21500, -45000, 450] yaw 62.0 pitch -5.0 hour 12.0, settled at frame 232. GPU memory: CDRAM 68782/94208 KB, main 9844/32768 KB; textures 436 (no mips 0, in main 0), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 21.63 | 0.01 | 0.00 | 100 | 25.91 | 4.09 | 521 | 319716 | 149 | 370 | 0 | 0 |
| flat_frag | 13.05 | 0.03 | -8.58 | 60 | 18.25 | 5.01 | 732 | 319716 | 43 | 0 | 0 | 0 |
| half_res_viewport | 16.56 | 0.01 | -5.07 | 77 | 22.12 | 5.37 | 521 | 319716 | 149 | 370 | 0 | 0 |
| terrain_1layer | 20.44 | 0.01 | -1.19 | 94 | 25.96 | 5.31 | 521 | 319716 | 149 | 294 | 0 | 0 |
| statics_off | 13.71 | 0.01 | -7.92 | 63 | 17.63 | 3.72 | 199 | 202417 | 27 | 223 | 533 | 0 |
| actors_off | 19.18 | 0.03 | -2.45 | 89 | 24.41 | 5.06 | 460 | 286137 | 132 | 297 | 61 | 0 |
| lod_off | 18.24 | 0.01 | -3.39 | 84 | 23.64 | 5.20 | 480 | 177305 | 148 | 334 | 41 | 0 |
| treelod_off | 21.42 | 0.02 | -0.21 | 99 | 26.95 | 5.32 | 503 | 317328 | 147 | 368 | 18 | 0 |
| grass_off | 21.62 | 0.03 | -0.01 | 100 | 27.18 | 5.39 | 521 | 319716 | 149 | 370 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fragment shading (baseline - flat_frag): 8.58 ms (40%); vertex + raster + HSR floor 13.05 ms
- pixel-proportional work from the 1/4-area viewport: 6.76 ms (31%), rest 14.87 ms
- full-detail statics: +7.92 ms (+37%) [statics_off]
- actors: +2.45 ms (+11%) [actors_off]
- object LOD: +3.39 ms (+16%) [lod_off]
- tree LOD cards: +0.21 ms (+1%) [treelod_off]
- grass: +0.01 ms (+0%) [grass_off]
- terrain layers 2-5: +1.19 ms (+6%) [terrain_1layer]

## bridge

Pose [21600, -45600, -3] yaw 20.0 pitch 0.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 71908/94208 KB, main 9844/32768 KB; textures 444 (no mips 0, in main 0), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 19.83 | 0.00 | 0.00 | 100 | 23.32 | 3.32 | 428 | 274448 | 118 | 325 | 0 | 0 |
| flat_frag | 11.86 | 0.06 | -7.97 | 60 | 15.99 | 3.93 | 575 | 274448 | 40 | 0 | 0 | 0 |
| half_res_viewport | 14.51 | 0.05 | -5.32 | 73 | 18.95 | 4.27 | 428 | 274448 | 118 | 325 | 0 | 0 |
| terrain_1layer | 19.57 | 0.05 | -0.26 | 99 | 24.00 | 4.24 | 428 | 274448 | 118 | 226 | 0 | 0 |
| statics_off | 12.71 | 0.02 | -7.12 | 64 | 15.78 | 2.89 | 158 | 174911 | 24 | 197 | 417 | 0 |
| actors_off | 17.90 | 0.01 | -1.93 | 90 | 22.12 | 4.03 | 383 | 245617 | 103 | 274 | 45 | 0 |
| lod_off | 16.79 | 0.00 | -3.04 | 85 | 21.15 | 4.17 | 406 | 156554 | 117 | 303 | 22 | 0 |
| treelod_off | 19.54 | 0.00 | -0.29 | 99 | 23.97 | 4.23 | 408 | 272628 | 117 | 324 | 20 | 0 |
| grass_off | 19.80 | 0.06 | -0.03 | 100 | 24.30 | 4.29 | 428 | 274448 | 118 | 325 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fragment shading (baseline - flat_frag): 7.97 ms (40%); vertex + raster + HSR floor 11.86 ms
- pixel-proportional work from the 1/4-area viewport: 7.10 ms (36%), rest 12.74 ms
- full-detail statics: +7.12 ms (+36%) [statics_off]
- actors: +1.93 ms (+10%) [actors_off]
- object LOD: +3.04 ms (+15%) [lod_off]
- tree LOD cards: +0.29 ms (+1%) [treelod_off]
- grass: +0.03 ms (+0%) [grass_off]
- terrain layers 2-5: +0.26 ms (+1%) [terrain_1layer]

## city

Pose [24500, -7200, -3000] yaw 30.0 pitch -5.0 hour 12.0, settled at frame 442. GPU memory: CDRAM 91145/94208 KB, main 9844/32768 KB; textures 614 (no mips 0, in main 0), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 22.10 | 0.01 | 0.00 | 100 | 27.05 | 4.74 | 665 | 332387 | 141 | 457 | 0 | 0 |
| flat_frag | 14.45 | 0.01 | -7.65 | 65 | 19.98 | 5.36 | 796 | 332387 | 56 | 0 | 0 | 0 |
| half_res_viewport | 16.95 | 0.04 | -5.14 | 77 | 23.18 | 6.04 | 665 | 332387 | 141 | 457 | 0 | 0 |
| terrain_1layer | 22.08 | 0.01 | -0.02 | 100 | 28.26 | 5.98 | 665 | 332387 | 141 | 404 | 0 | 0 |
| statics_off | 14.39 | 0.01 | -7.71 | 65 | 18.74 | 4.15 | 270 | 173819 | 49 | 272 | 526 | 0 |
| actors_off | 19.26 | 0.07 | -2.84 | 87 | 25.12 | 5.67 | 587 | 287178 | 122 | 368 | 78 | 0 |
| lod_off | 19.50 | 0.01 | -2.60 | 88 | 25.58 | 5.90 | 628 | 239242 | 140 | 423 | 37 | 0 |
| treelod_off | 21.84 | 0.02 | -0.26 | 99 | 28.11 | 6.11 | 654 | 329649 | 140 | 456 | 11 | 0 |
| grass_off | 22.12 | 0.03 | 0.02 | 100 | 28.34 | 6.04 | 665 | 332387 | 141 | 457 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fragment shading (baseline - flat_frag): 7.65 ms (35%); vertex + raster + HSR floor 14.45 ms
- pixel-proportional work from the 1/4-area viewport: 6.86 ms (31%), rest 15.24 ms
- full-detail statics: +7.71 ms (+35%) [statics_off]
- actors: +2.84 ms (+13%) [actors_off]
- object LOD: +2.60 ms (+12%) [lod_off]
- tree LOD cards: +0.26 ms (+1%) [treelod_off]
- grass: -0.02 ms (-0%) [grass_off]
- terrain layers 2-5: +0.02 ms (+0%) [terrain_1layer]

## flythrough_mid

Pose [19000, -30000, 2500] yaw 10.0 pitch -8.0 hour 12.0, settled at frame 181. GPU memory: CDRAM 76421/94208 KB, main 9844/32768 KB; textures 501 (no mips 0, in main 0), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 12.12 | 0.03 | 0.00 | 100 | 13.79 | 1.50 | 243 | 198826 | 28 | 234 | 0 | 0 |
| flat_frag | 7.17 | 0.00 | -4.94 | 59 | 8.80 | 1.45 | 248 | 198826 | 24 | 0 | 0 | 0 |
| half_res_viewport | 10.50 | 0.02 | -1.62 | 87 | 12.40 | 1.72 | 243 | 198826 | 28 | 234 | 0 | 0 |
| terrain_1layer | 11.42 | 0.01 | -0.70 | 94 | 13.25 | 1.65 | 243 | 198826 | 28 | 106 | 0 | 0 |
| statics_off | 11.10 | 0.01 | -1.02 | 92 | 12.77 | 1.50 | 190 | 165790 | 19 | 206 | 58 | 0 |
| actors_off | 11.50 | 0.00 | -0.62 | 95 | 13.29 | 1.62 | 220 | 183723 | 20 | 205 | 23 | 0 |
| lod_off | 10.38 | 0.02 | -1.73 | 86 | 12.18 | 1.64 | 221 | 85325 | 27 | 210 | 22 | 0 |
| treelod_off | 11.20 | 0.04 | -0.92 | 92 | 12.98 | 1.60 | 193 | 196298 | 27 | 233 | 50 | 0 |
| grass_off | 12.01 | 0.04 | -0.11 | 99 | 13.89 | 1.68 | 229 | 195610 | 26 | 229 | 14 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- fragment shading (baseline - flat_frag): 4.94 ms (41%); vertex + raster + HSR floor 7.17 ms
- pixel-proportional work from the 1/4-area viewport: 2.16 ms (18%), rest 9.96 ms
- full-detail statics: +1.02 ms (+8%) [statics_off]
- actors: +0.62 ms (+5%) [actors_off]
- object LOD: +1.73 ms (+14%) [lod_off]
- tree LOD cards: +0.92 ms (+8%) [treelod_off]
- grass: +0.11 ms (+1%) [grass_off]
- terrain layers 2-5: +0.70 ms (+6%) [terrain_1layer]

## Summary

| pose | baseline ms | floor ms | fragment ms | pixel-proportional ms |
|---|---:|---:|---:|---:|
| approach_peak | 21.63 | - | 8.58 | 6.76 |
| bridge | 19.83 | - | 7.97 | 7.10 |
| city | 22.10 | - | 7.65 | 6.86 |
| flythrough_mid | 12.12 | - | 4.94 | 2.16 |
