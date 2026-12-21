# Benchmark summary (/Users/jwalr/.t3/worktrees/OpenSK-Vita/t3-cad45a32-93122bf637c5e1ee/bench/hardware/engine_20261222_0428_13d7176d_c6_merged_routes/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 1321 | 16.71 | 16.68 | 17.07 | 17.35 | 19.96 | 33.54 | 7.462 | 9.936 | 386 | 148211 | 94 | 296 | 27.9/55.6/1.1 | 131 | 0 | 2 | 16.71 / 17.35 / 33.87 | 2 |
| riverwood_bridge_idle | HARDWARE | 1801 | 16.68 | 16.68 | 16.79 | 16.92 | 17.31 | 19.56 | 9.405 | 10.773 | 478 | 199354 | 107 | 386 | 20.2/54.7/0.9 | 0 | 0 | 0 | 16.68 / 16.92 / 21.43 | 0 |
| riverwood_interior | HARDWARE | 947 | 16.68 | 16.68 | 16.75 | 16.81 | 16.89 | 17.11 | 5.111 | 6.365 | 209 | 53759 | 52 | 168 | 11.2/54.0/0.9 | 0 | 0 | 0 | 16.68 / 16.81 / 17.11 | 0 |
| riverwood_walk | HARDWARE | 867 | 16.72 | 16.68 | 16.84 | 17.14 | 21.05 | 33.34 | 7.501 | 9.596 | 323 | 141472 | 87 | 272 | 21.7/54.0/0.9 | 17 | 0 | 2 | 16.72 / 17.14 / 33.34 | 2 |
| riverwood_whiterun_flythrough | HARDWARE | 1621 | 16.73 | 16.68 | 17.16 | 17.51 | 21.36 | 33.32 | 7.773 | 11.093 | 403 | 134954 | 104 | 307 | 23.8/61.5/2.0 | 85 | 0 | 4 | 16.73 / 17.51 / 33.35 | 4 |
| whiterun_city | HARDWARE | 1441 | 16.73 | 16.68 | 16.90 | 17.43 | 22.26 | 33.36 | 9.607 | 12.040 | 430 | 157900 | 113 | 402 | 32.9/55.2/1.0 | 5 | 0 | 4 | 16.73 / 17.43 / 33.40 | 4 |
| whiterun_plains_vista | HARDWARE | 1201 | 16.68 | 16.68 | 16.76 | 16.80 | 16.82 | 16.85 | 4.829 | 5.920 | 233 | 120449 | 44 | 186 | 16.4/34.5/0.6 | 0 | 0 | 0 | 16.68 / 16.80 / 16.86 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
