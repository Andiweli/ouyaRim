# Benchmark summary (/Users/jwalr/.t3/worktrees/OpenSK-Vita/t3-cad45a32-93122bf637c5e1ee/bench/hardware/engine_20261222_0408_a575baba+_c6_after_routes/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 1321 | 16.75 | 16.68 | 18.33 | 21.44 | 24.73 | 33.94 | 10.512 | 15.733 | 395 | 147056 | 139 | 285 | 28.2/55.9/1.1 | 61 | 0 | 3 | 16.75 / 21.44 / 34.74 | 3 |
| riverwood_bridge_idle | HARDWARE | 1801 | 16.68 | 16.69 | 16.99 | 17.21 | 17.76 | 20.52 | 10.478 | 12.650 | 491 | 195730 | 191 | 376 | 20.2/55.0/0.9 | 0 | 0 | 0 | 16.68 / 17.21 / 21.08 | 0 |
| riverwood_interior | HARDWARE | 947 | 16.68 | 16.68 | 16.74 | 17.12 | 17.27 | 17.55 | 5.634 | 7.362 | 212 | 54074 | 75 | 163 | 11.2/53.9/0.9 | 0 | 0 | 0 | 16.68 / 17.12 / 17.55 | 0 |
| riverwood_walk | HARDWARE | 868 | 16.76 | 16.68 | 17.14 | 21.16 | 27.19 | 33.30 | 9.743 | 12.734 | 323 | 139282 | 124 | 261 | 21.7/54.0/0.9 | 7 | 0 | 4 | 16.76 / 21.16 / 33.30 | 4 |
| riverwood_whiterun_flythrough | HARDWARE | 1621 | 16.75 | 16.68 | 18.65 | 21.16 | 25.39 | 36.63 | 11.366 | 16.592 | 404 | 133961 | 139 | 293 | 23.8/61.5/2.0 | 38 | 0 | 5 | 16.75 / 21.16 / 38.53 | 5 |
| whiterun_city | HARDWARE | 1441 | 17.89 | 16.71 | 32.80 | 34.47 | 35.28 | 37.15 | 12.474 | 16.969 | 445 | 159729 | 138 | 407 | 32.9/55.2/1.0 | 6 | 0 | 100 | 17.89 / 34.47 / 37.41 | 100 |
| whiterun_plains_vista | HARDWARE | 1201 | 16.68 | 16.66 | 16.99 | 17.14 | 17.59 | 19.90 | 5.745 | 7.367 | 237 | 120432 | 60 | 182 | 16.4/34.3/0.6 | 0 | 0 | 0 | 16.68 / 17.14 / 20.19 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
