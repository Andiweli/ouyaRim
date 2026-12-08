# GPU attribution matrix

Label: **HARDWARE**; build abdec76; 28 rows.

Samples per row 16, warm-up 6 frames, passes 2, run time 52.8 s.

GPU time = sampled frame, sceGxmEndScene -> fragment done, median per row, then median over passes (`clean` timing: vblank 0, display queue drained, GPU idle at scene start). Scene = sceGxmBeginScene -> done (includes vertex work overlapped with CPU submission). Spread = max - min over passes.


## approach_peak

Pose [14931, -48534, 895] yaw 62.0 pitch -5.0 hour 12.0, settled at frame 254. GPU memory: CDRAM 62817/81920 KB, main 8312/32768 KB; textures 452 (no mips 0, in main 0), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 36.52 | 0.06 | 0.00 | 100 | 50.41 | 13.72 | 2154 | 656302 | 52 | 717 | 0 | 0 |
| flat_half_res | 24.48 | 0.01 | -12.04 | 67 | 37.23 | 12.55 | 2154 | 656302 | 47 | 0 | 0 | 0 |
| draw_dup | 33.26 | 3.61 | -3.26 | 91 | 55.62 | 20.95 | 4308 | 656302 | 52 | 717 | 0 | 0 |
| draw_split | 35.30 | 0.18 | -1.22 | 97 | 56.26 | 21.05 | 4304 | 656302 | 52 | 717 | 0 | 0 |
| draw_cpu_pad | 36.38 | 0.03 | -0.14 | 100 | 53.13 | 16.62 | 2154 | 656302 | 52 | 717 | 0 | 0 |
| lodblk_lod_off | 36.48 | 0.09 | -0.04 | 100 | 50.44 | 13.86 | 2154 | 656302 | 52 | 717 | 0 | 0 |
| baseline_end | 36.56 | 0.12 | 0.04 | 100 | 50.45 | 13.74 | 2154 | 656302 | 52 | 717 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- T-D1 LOD-block levels (full-detail blocks minus levels): -0.04 ms saved (-0%) [lodblk_lod_off]
- T-D1 fixed per-draw cost (same state, degenerate triangle): -3257 us for 2154 extra draws = -1.51 us/draw -> -3.26 ms (-9%) of this pose's 2154 draws [draw_dup]
- T-D1 per-draw cost incl. per-tile state (draw split in two; + shared vertices): -1220 us for 2150 extra draws = -0.57 us/draw -> -1.22 ms (-3%) of this pose's 2154 draws [draw_split]
- T-D1 control (draw_dup's CPU block build, no draw): -0.14 ms (~0 = GPU time does not depend on CPU submit time; else read dup/split against it) [draw_cpu_pad]
- drift (baseline_end - baseline): +0.04 ms

## riverwood_bridge

Pose [21600, -45600, -3] yaw 20.0 pitch 0.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 73217/81920 KB, main 8312/32768 KB; textures 486 (no mips 0, in main 0), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 28.32 | 0.18 | 0.00 | 100 | 36.62 | 8.00 | 1168 | 482507 | 38 | 656 | 0 | 0 |
| flat_half_res | 15.96 | 0.05 | -12.36 | 56 | 23.25 | 7.16 | 1168 | 482507 | 34 | 0 | 0 | 0 |
| draw_dup | 31.23 | 0.12 | 2.91 | 110 | 42.11 | 10.72 | 2336 | 482507 | 38 | 656 | 0 | 0 |
| draw_split | 32.30 | 0.46 | 3.98 | 114 | 43.18 | 10.72 | 2334 | 482507 | 38 | 656 | 0 | 0 |
| draw_cpu_pad | 26.87 | 0.11 | -1.45 | 95 | 36.63 | 9.57 | 1168 | 482507 | 38 | 656 | 0 | 0 |
| lodblk_lod_off | 28.35 | 0.40 | 0.03 | 100 | 36.80 | 8.13 | 1168 | 482507 | 38 | 656 | 0 | 0 |
| baseline_end | 26.88 | 0.06 | -1.44 | 95 | 35.05 | 8.02 | 1168 | 482507 | 38 | 656 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- T-D1 LOD-block levels (full-detail blocks minus levels): +0.03 ms saved (+0%) [lodblk_lod_off]
- T-D1 fixed per-draw cost (same state, degenerate triangle): +2912 us for 1168 extra draws = 2.49 us/draw -> 2.91 ms (10%) of this pose's 1168 draws [draw_dup]
- T-D1 per-draw cost incl. per-tile state (draw split in two; + shared vertices): +3982 us for 1166 extra draws = 3.41 us/draw -> 3.99 ms (14%) of this pose's 1168 draws [draw_split]
- T-D1 control (draw_dup's CPU block build, no draw): -1.45 ms (~0 = GPU time does not depend on CPU submit time; else read dup/split against it) [draw_cpu_pad]
- drift (baseline_end - baseline): -1.44 ms

## Summary

| pose | baseline ms | floor ms | fragment ms | pixel-proportional ms |
|---|---:|---:|---:|---:|
| approach_peak | 36.52 | - | - | - |
| riverwood_bridge | 28.32 | - | - | - |
