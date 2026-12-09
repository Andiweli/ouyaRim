# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1641_123f60d_cpu60_m3/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 1321 | 17.07 | 16.68 | 16.73 | 33.37 | 33.39 | 33.40 | 9.016 | 12.577 | 496 | 231886 | 124 | 362 | 30.7/47.8/1.0 | 6 | 0 | 31 | 17.07 / 33.37 / 33.41 | 31 |
| riverwood_bridge_idle | HARDWARE | 1801 | 16.68 | 16.68 | 16.72 | 16.74 | 17.15 | 19.65 | 7.147 | 7.769 | 362 | 201819 | 91 | 292 | 30.7/48.9/1.0 | 0 | 0 | 0 | 16.68 / 16.74 / 22.03 | 0 |
| riverwood_interior | HARDWARE | 1321 | 16.68 | 16.68 | 16.72 | 16.73 | 17.24 | 19.53 | 4.410 | 5.513 | 228 | 54465 | 43 | 124 | 15.6/52.0/1.0 | 0 | 0 | 0 | 16.68 / 16.73 / 21.82 | 0 |
| riverwood_walk | HARDWARE | 841 | 16.68 | 16.68 | 16.72 | 16.74 | 16.85 | 17.20 | 7.469 | 10.005 | 363 | 192945 | 88 | 271 | 25.9/52.0/1.0 | 0 | 0 | 0 | 16.68 / 16.74 / 17.20 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 1621 | 17.05 | 16.68 | 16.73 | 33.37 | 33.38 | 33.42 | 8.876 | 12.162 | 518 | 228380 | 143 | 450 | 28.8/52.0/4.0 | 0 | 0 | 36 | 17.05 / 33.37 / 33.43 | 36 |
| whiterun_city | HARDWARE | 1441 | 18.64 | 16.68 | 33.37 | 33.40 | 33.47 | 33.87 | 9.800 | 13.591 | 601 | 274931 | 116 | 412 | 33.1/52.3/0.4 | 3 | 0 | 169 | 18.64 / 33.40 / 33.88 | 169 |
| whiterun_plains_vista | HARDWARE | 1201 | 16.68 | 16.68 | 16.72 | 16.73 | 17.23 | 19.46 | 4.878 | 5.509 | 299 | 235539 | 48 | 270 | 17.6/28.1/2.4 | 0 | 0 | 0 | 16.68 / 16.73 / 21.68 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
