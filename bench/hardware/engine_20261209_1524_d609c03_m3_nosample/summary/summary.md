# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1524_d609c03_m3_nosample/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 1321 | 17.10 | 16.68 | 16.73 | 33.37 | 33.38 | 33.41 | 10.002 | 13.604 | 495 | 232216 | 122 | 362 | 31.0/47.4/1.0 | 16 | 0 | 33 | 17.10 / 33.37 / 33.41 | 33 |
| riverwood_bridge_idle | HARDWARE | 1801 | 16.68 | 16.68 | 16.72 | 16.73 | 17.14 | 19.60 | 7.772 | 8.468 | 362 | 201819 | 94 | 293 | 31.0/48.5/1.0 | 0 | 0 | 0 | 16.68 / 16.73 / 21.97 | 0 |
| riverwood_interior | HARDWARE | 1321 | 16.68 | 16.68 | 16.72 | 16.73 | 16.86 | 17.19 | 4.802 | 5.998 | 223 | 52465 | 42 | 119 | 15.6/52.0/1.0 | 0 | 0 | 0 | 16.68 / 16.73 / 17.20 | 0 |
| riverwood_walk | HARDWARE | 841 | 16.68 | 16.68 | 16.72 | 16.74 | 16.90 | 17.23 | 7.978 | 10.646 | 363 | 192848 | 91 | 271 | 25.9/52.0/1.0 | 0 | 0 | 0 | 16.68 / 16.74 / 17.23 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 1621 | 17.05 | 16.68 | 16.73 | 33.37 | 33.38 | 33.42 | 9.480 | 12.820 | 518 | 228260 | 144 | 451 | 28.8/52.0/4.0 | 0 | 0 | 36 | 17.05 / 33.37 / 33.42 | 36 |
| whiterun_city | HARDWARE | 1441 | 18.71 | 16.68 | 33.37 | 33.40 | 33.40 | 33.41 | 11.092 | 15.293 | 600 | 274405 | 119 | 413 | 33.2/52.4/0.4 | 3 | 0 | 176 | 18.71 / 33.40 / 33.41 | 176 |
| whiterun_plains_vista | HARDWARE | 1201 | 16.68 | 16.68 | 16.72 | 16.73 | 16.88 | 17.22 | 5.107 | 5.746 | 297 | 235697 | 46 | 269 | 17.6/26.6/2.4 | 0 | 0 | 0 | 16.68 / 16.73 / 17.23 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
