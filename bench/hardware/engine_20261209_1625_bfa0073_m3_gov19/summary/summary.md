# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1625_bfa0073_m3_gov19/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 1321 | 17.38 | 16.68 | 16.77 | 33.37 | 33.43 | 33.66 | 10.154 | 14.138 | 519 | 250698 | 129 | 370 | 30.7/47.6/1.0 | 6 | 0 | 55 | 17.38 / 33.37 / 33.90 | 55 |
| riverwood_bridge_idle | HARDWARE | 1801 | 16.68 | 16.68 | 16.72 | 16.73 | 17.14 | 19.68 | 8.034 | 8.687 | 394 | 243521 | 104 | 291 | 30.7/48.7/1.0 | 0 | 0 | 0 | 16.68 / 16.73 / 22.01 | 0 |
| riverwood_interior | HARDWARE | 1321 | 16.68 | 16.68 | 16.72 | 16.73 | 17.23 | 19.55 | 4.758 | 6.020 | 229 | 54895 | 43 | 125 | 15.6/52.0/1.0 | 0 | 0 | 0 | 16.68 / 16.73 / 21.84 | 0 |
| riverwood_walk | HARDWARE | 841 | 16.74 | 16.68 | 16.72 | 16.75 | 22.41 | 33.40 | 8.209 | 10.878 | 390 | 221108 | 91 | 275 | 25.9/52.0/1.0 | 0 | 0 | 3 | 16.74 / 16.75 / 33.40 | 3 |
| riverwood_whiterun_flythrough | HARDWARE | 1621 | 17.19 | 16.68 | 16.73 | 33.37 | 33.39 | 33.41 | 9.734 | 13.161 | 539 | 241737 | 149 | 454 | 28.8/52.0/4.0 | 0 | 0 | 49 | 17.19 / 33.37 / 33.42 | 49 |
| whiterun_city | HARDWARE | 1441 | 18.92 | 16.68 | 33.37 | 33.40 | 33.40 | 33.41 | 11.121 | 15.015 | 615 | 287057 | 121 | 417 | 33.1/52.3/0.4 | 2 | 0 | 193 | 18.92 / 33.40 / 33.42 | 193 |
| whiterun_plains_vista | HARDWARE | 1201 | 16.68 | 16.68 | 16.72 | 16.72 | 17.23 | 19.47 | 5.126 | 5.792 | 297 | 236371 | 46 | 270 | 17.6/28.0/2.4 | 0 | 0 | 0 | 16.68 / 16.72 / 21.68 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
