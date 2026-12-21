# Benchmark summary (/private/tmp/claude-501/-Users-jwalr--t3-worktrees-OpenSK-Vita-t3-cad45a32-93122bf637c5e1ee/01bbf680-b5db-4f1c-94d6-da1cc7d45496/scratchpad/basewt/bench/hardware/engine_20261222_0404_4e009f58_c6_base_routes/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 1321 | 16.73 | 16.68 | 18.38 | 21.00 | 23.84 | 33.90 | 10.487 | 15.474 | 395 | 147122 | 140 | 285 | 28.2/55.9/1.1 | 64 | 0 | 3 | 16.73 / 21.00 / 34.10 | 3 |
| riverwood_bridge_idle | HARDWARE | 1801 | 16.68 | 16.69 | 16.95 | 17.09 | 17.76 | 20.91 | 10.454 | 12.509 | 492 | 198100 | 194 | 379 | 20.2/55.0/0.9 | 0 | 0 | 0 | 16.68 / 17.09 / 21.43 | 0 |
| riverwood_interior | HARDWARE | 947 | 16.68 | 16.68 | 16.75 | 17.07 | 17.35 | 17.70 | 5.611 | 7.292 | 212 | 54042 | 78 | 163 | 11.2/53.9/0.9 | 0 | 0 | 0 | 16.68 / 17.07 / 17.70 | 0 |
| riverwood_walk | HARDWARE | 868 | 16.76 | 16.68 | 17.11 | 21.32 | 27.20 | 33.26 | 9.736 | 12.607 | 323 | 139884 | 124 | 261 | 21.7/53.9/0.9 | 8 | 0 | 4 | 16.76 / 21.32 / 33.26 | 4 |
| riverwood_whiterun_flythrough | HARDWARE | 1621 | 16.75 | 16.67 | 18.69 | 21.07 | 25.76 | 36.33 | 11.345 | 16.540 | 406 | 135031 | 139 | 294 | 23.5/61.5/2.2 | 65 | 0 | 5 | 16.75 / 21.07 / 39.30 | 5 |
| whiterun_city | HARDWARE | 1441 | 17.92 | 16.71 | 32.71 | 34.09 | 34.72 | 36.34 | 12.357 | 16.735 | 446 | 159681 | 139 | 408 | 32.9/55.2/1.0 | 3 | 0 | 106 | 17.92 / 34.09 / 37.56 | 106 |
| whiterun_plains_vista | HARDWARE | 1201 | 16.68 | 16.67 | 16.98 | 17.16 | 17.96 | 20.96 | 5.835 | 7.492 | 241 | 120830 | 62 | 186 | 16.4/34.3/0.8 | 0 | 0 | 0 | 16.68 / 17.16 / 21.10 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
