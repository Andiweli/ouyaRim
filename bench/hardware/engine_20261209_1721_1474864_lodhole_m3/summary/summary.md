# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1721_1474864_lodhole_m3/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 1321 | 17.66 | 16.68 | 33.33 | 33.40 | 33.40 | 33.41 | 9.055 | 12.739 | 494 | 249690 | 126 | 368 | 30.7/47.5/1.0 | 6 | 0 | 77 | 17.66 / 33.40 / 33.41 | 77 |
| riverwood_bridge_idle | HARDWARE | 1801 | 16.68 | 16.68 | 16.72 | 16.74 | 17.14 | 19.64 | 7.286 | 8.097 | 369 | 214183 | 95 | 299 | 30.7/48.6/1.0 | 0 | 0 | 0 | 16.68 / 16.74 / 22.03 | 0 |
| riverwood_interior | HARDWARE | 1321 | 16.68 | 16.68 | 16.72 | 16.73 | 17.25 | 19.58 | 4.385 | 5.432 | 228 | 54477 | 43 | 124 | 15.6/52.0/1.0 | 0 | 0 | 0 | 16.68 / 16.73 / 21.88 | 0 |
| riverwood_walk | HARDWARE | 841 | 16.68 | 16.68 | 16.72 | 16.74 | 16.86 | 17.21 | 7.494 | 10.040 | 364 | 199049 | 90 | 275 | 25.9/52.0/1.0 | 0 | 0 | 0 | 16.68 / 16.74 / 17.21 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 1621 | 17.35 | 16.68 | 16.75 | 33.37 | 33.38 | 33.42 | 8.915 | 12.277 | 523 | 247464 | 145 | 457 | 29.1/52.0/4.0 | 0 | 0 | 65 | 17.35 / 33.37 / 33.42 | 65 |
| whiterun_city | HARDWARE | 1441 | 19.98 | 16.69 | 33.37 | 33.40 | 33.41 | 33.41 | 9.902 | 13.648 | 603 | 290800 | 123 | 416 | 34.0/52.0/0.4 | 4 | 0 | 285 | 19.98 / 33.40 / 33.41 | 285 |
| whiterun_plains_vista | HARDWARE | 1201 | 16.68 | 16.68 | 16.72 | 16.74 | 17.22 | 19.46 | 4.924 | 5.563 | 297 | 237205 | 49 | 272 | 18.2/28.1/2.4 | 0 | 0 | 0 | 16.68 / 16.74 / 21.65 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
