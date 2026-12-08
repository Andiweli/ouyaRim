# GPU attribution matrix

Label: **HARDWARE**; build 49bf0a7; 36 rows.

Samples per row 16, warm-up 6 frames, passes 2, run time 53.9 s.

GPU time = sampled frame, sceGxmEndScene -> fragment done, median per row, then median over passes (`clean` timing: vblank 0, display queue drained, GPU idle at scene start). Scene = sceGxmBeginScene -> done (includes vertex work overlapped with CPU submission). Spread = max - min over passes.


## approach_peak

Pose [14931, -48534, 895] yaw 62.0 pitch -5.0 hour 12.0, settled at frame 252. GPU memory: CDRAM 62844/81920 KB, main 8312/32768 KB; textures 452 (no mips 0, in main 0), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 31.85 | 0.04 | 0.00 | 100 | 46.94 | 14.92 | 2154 | 656302 | 89 | 903 | 0 | 0 |
| no_discard | 22.99 | 0.07 | -8.86 | 72 | 38.07 | 14.93 | 2154 | 656302 | 89 | 903 | 0 | 0 |
| discard_off | 21.02 | 0.02 | -10.83 | 66 | 33.29 | 12.08 | 1359 | 517083 | 44 | 668 | 795 | 0 |
| at_state_order | 31.88 | 0.03 | 0.04 | 100 | 46.58 | 14.53 | 2154 | 656302 | 52 | 719 | 0 | 0 |
| at_prepass | 41.11 | 0.10 | 9.26 | 129 | 60.10 | 18.84 | 2946 | 795250 | 131 | 1136 | 0 | 32640 |
| baseline_end | 31.84 | 0.05 | -0.01 | 100 | 46.93 | 14.95 | 2154 | 656302 | 89 | 903 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- all alpha-tested draws: +10.83 ms (+34%) [discard_off]
- discard instruction (vs opaque): +8.86 ms (+28%) [no_discard]
- T-F1 alpha-test distance-band order (state order minus bands): +0.04 ms saved (+0%) [at_state_order]
- T-F1 depth prepass experiment (negative = the prepass costs more): +9.26 ms saved (+29%) [at_prepass]
- drift (baseline_end - baseline): -0.01 ms

## riverwood_bridge

Pose [21600, -45600, -3] yaw 20.0 pitch 0.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 73254/81920 KB, main 8312/32768 KB; textures 486 (no mips 0, in main 0), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 26.43 | 0.08 | 0.00 | 100 | 35.30 | 8.66 | 1168 | 483295 | 74 | 771 | 0 | 0 |
| no_discard | 19.94 | 0.03 | -6.49 | 75 | 28.78 | 8.62 | 1168 | 483295 | 74 | 771 | 0 | 0 |
| discard_off | 17.53 | 0.00 | -8.90 | 66 | 24.90 | 7.20 | 772 | 391193 | 32 | 613 | 396 | 0 |
| at_state_order | 26.29 | 0.06 | -0.14 | 99 | 34.87 | 8.41 | 1168 | 483295 | 38 | 658 | 0 | 0 |
| at_prepass | 32.16 | 0.06 | 5.73 | 122 | 42.97 | 10.63 | 1564 | 575397 | 116 | 929 | 0 | 0 |
| baseline_end | 26.46 | 0.03 | 0.02 | 100 | 35.28 | 8.64 | 1168 | 483295 | 74 | 771 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- all alpha-tested draws: +8.90 ms (+34%) [discard_off]
- discard instruction (vs opaque): +6.49 ms (+25%) [no_discard]
- T-F1 alpha-test distance-band order (state order minus bands): -0.14 ms saved (-1%) [at_state_order]
- T-F1 depth prepass experiment (negative = the prepass costs more): +5.73 ms saved (+22%) [at_prepass]
- drift (baseline_end - baseline): +0.02 ms

## riverwood_overlook

Pose [17500, -53500, 4600] yaw 30.0 pitch -15.0 hour 12.0, settled at frame 150. GPU memory: CDRAM 74838/81920 KB, main 8312/32768 KB; textures 490 (no mips 0, in main 0), meshes in main 0.

| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris | prog | tex | skipped | depth probe |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| baseline | 22.88 | 0.02 | 0.00 | 100 | 31.27 | 8.24 | 1196 | 402532 | 37 | 455 | 0 | 0 |
| no_discard | 18.20 | 0.03 | -4.68 | 80 | 26.60 | 8.23 | 1196 | 402532 | 37 | 455 | 0 | 0 |
| discard_off | 16.02 | 0.00 | -6.86 | 70 | 22.89 | 6.70 | 732 | 324055 | 16 | 335 | 464 | 0 |
| at_state_order | 22.83 | 0.03 | -0.04 | 100 | 31.13 | 8.12 | 1196 | 402532 | 22 | 377 | 0 | 0 |
| at_prepass | 26.25 | 0.01 | 3.37 | 115 | 36.92 | 10.52 | 1659 | 480850 | 57 | 574 | 0 | 0 |
| baseline_end | 22.89 | 0.03 | 0.01 | 100 | 31.29 | 8.24 | 1196 | 402532 | 37 | 455 | 0 | 0 |

Derived (costs are baseline minus variant; overlapping categories do not add up exactly):

- all alpha-tested draws: +6.86 ms (+30%) [discard_off]
- discard instruction (vs opaque): +4.68 ms (+20%) [no_discard]
- T-F1 alpha-test distance-band order (state order minus bands): -0.04 ms saved (-0%) [at_state_order]
- T-F1 depth prepass experiment (negative = the prepass costs more): +3.37 ms saved (+15%) [at_prepass]
- drift (baseline_end - baseline): +0.01 ms

## Summary

| pose | baseline ms | floor ms | fragment ms | pixel-proportional ms |
|---|---:|---:|---:|---:|
| approach_peak | 31.85 | - | - | - |
| riverwood_bridge | 26.43 | - | - | - |
| riverwood_overlook | 22.88 | - | - | - |
