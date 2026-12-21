# GPU attribution matrix

Label: **HARDWARE**; build 4e009f58; 6 rows.

Samples per row 24, warm-up 6 frames, passes 2, run time 24.6 s.

GPU time = sampled frame, sceGxmEndScene -> fragment done, median per row, then median over passes (`clean` timing: vblank 0, display queue drained, GPU idle at scene start). Scene = sceGxmBeginScene -> done (includes vertex work overlapped with CPU submission). Spread = max - min over passes.


## riverwood_snow

Pose [17225, -47204, 64] yaw 58.7 pitch 10.0 hour 12.0, settled at frame 223. GPU memory: CDRAM 76383/94208 KB, main 17889/32768 KB; textures 490 (no mips 0, in main 0), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 21.56 | 0.00 | 0.00 | 100 | 31.17 | 8.88 | 735 | 317567 | 265 | 393 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):


## riverwood_snow_up

Pose [17225, -47204, 64] yaw 58.7 pitch -20.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 76500/94208 KB, main 17889/32768 KB; textures 490 (no mips 0, in main 0), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 21.23 | 0.01 | 0.00 | 100 | 30.64 | 8.60 | 714 | 309787 | 266 | 392 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):


## riverwood_clear

Pose [17225, -47204, 64] yaw 58.7 pitch 10.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 77183/94208 KB, main 17889/32768 KB; textures 492 (no mips 0, in main 0), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 21.56 | 0.01 | 0.00 | 100 | 31.17 | 8.82 | 736 | 316402 | 266 | 395 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):


## Summary

| pose | baseline ms | floor ms | fragment ms | pixel-proportional ms |
|---|---:|---:|---:|---:|
| riverwood_snow | 21.56 | - | - | - |
| riverwood_snow_up | 21.23 | - | - | - |
| riverwood_clear | 21.56 | - | - | - |
