# GPU attribution matrix

Label: **HARDWARE**; build a575baba+; 6 rows.

Samples per row 24, warm-up 6 frames, passes 2, run time 24.6 s.

GPU time = sampled frame, sceGxmEndScene -> fragment done, median per row, then median over passes (`clean` timing: vblank 0, display queue drained, GPU idle at scene start). Scene = sceGxmBeginScene -> done (includes vertex work overlapped with CPU submission). Spread = max - min over passes.


## riverwood_snow

Pose [17225, -47204, 64] yaw 58.7 pitch 10.0 hour 12.0, settled at frame 226. GPU memory: CDRAM 76496/94208 KB, main 17889/32768 KB; textures 491 (no mips 0, in main 0), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 21.67 | 0.01 | 0.00 | 100 | 31.11 | 8.75 | 735 | 318535 | 271 | 395 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):


## riverwood_snow_up

Pose [17225, -47204, 64] yaw 58.7 pitch -20.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 76613/94208 KB, main 17889/32768 KB; textures 491 (no mips 0, in main 0), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 21.43 | 0.02 | 0.00 | 100 | 30.75 | 8.49 | 714 | 310731 | 272 | 391 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):


## riverwood_clear

Pose [17225, -47204, 64] yaw 58.7 pitch 10.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 77296/94208 KB, main 17889/32768 KB; textures 493 (no mips 0, in main 0), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 21.42 | 0.00 | 0.00 | 100 | 30.82 | 8.65 | 736 | 316386 | 272 | 396 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):


## Summary

| pose | baseline ms | floor ms | fragment ms | pixel-proportional ms |
|---|---:|---:|---:|---:|
| riverwood_snow | 21.67 | - | - | - |
| riverwood_snow_up | 21.43 | - | - | - |
| riverwood_clear | 21.42 | - | - | - |
