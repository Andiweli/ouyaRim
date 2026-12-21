# GPU attribution matrix

Label: **HARDWARE**; build a575baba+; 4 rows.

Samples per row 24, warm-up 6 frames, passes 2, run time 16.3 s.

GPU time = sampled frame, sceGxmEndScene -> fragment done, median per row, then median over passes (`clean` timing: vblank 0, display queue drained, GPU idle at scene start). Scene = sceGxmBeginScene -> done (includes vertex work overlapped with CPU submission). Spread = max - min over passes.


## alftand_ruins

Pose [-945, 4000, 716] yaw 169.0 pitch 0.0 hour 12.0, settled at frame 294. GPU memory: CDRAM 63153/94208 KB, main 17889/32768 KB; textures 388 (no mips 0, in main 0), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 21.71 | 0.00 | 0.00 | 100 | 25.29 | 3.38 | 267 | 72177 | 86 | 195 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):


## alftand_wall

Pose [-945, 4000, 716] yaw 120.0 pitch 0.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 63218/94208 KB, main 17889/32768 KB; textures 390 (no mips 0, in main 0), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 20.63 | 0.00 | 0.00 | 100 | 24.34 | 3.48 | 268 | 72143 | 90 | 200 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):


## Summary

| pose | baseline ms | floor ms | fragment ms | pixel-proportional ms |
|---|---:|---:|---:|---:|
| alftand_ruins | 21.71 | - | - | - |
| alftand_wall | 20.63 | - | - | - |
