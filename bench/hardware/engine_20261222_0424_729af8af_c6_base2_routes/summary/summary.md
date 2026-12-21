# Benchmark summary (/private/tmp/claude-501/-Users-jwalr--t3-worktrees-OpenSK-Vita-t3-cad45a32-93122bf637c5e1ee/01bbf680-b5db-4f1c-94d6-da1cc7d45496/scratchpad/basewt/bench/hardware/engine_20261222_0424_729af8af_c6_base2_routes/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 1321 | 16.70 | 16.68 | 17.06 | 17.43 | 18.84 | 26.15 | 7.511 | 10.123 | 386 | 148250 | 93 | 296 | 27.8/55.9/1.1 | 135 | 0 | 1 | 16.70 / 17.43 / 33.73 | 1 |
| riverwood_bridge_idle | HARDWARE | 1801 | 16.68 | 16.68 | 16.80 | 16.93 | 17.29 | 19.61 | 9.355 | 10.695 | 488 | 202732 | 109 | 390 | 20.2/55.0/0.9 | 0 | 0 | 0 | 16.68 / 16.93 / 21.48 | 0 |
| riverwood_interior | HARDWARE | 947 | 16.68 | 16.68 | 16.75 | 16.82 | 16.88 | 17.12 | 5.113 | 6.274 | 210 | 54047 | 52 | 170 | 11.2/53.9/0.9 | 0 | 0 | 0 | 16.68 / 16.82 / 17.12 | 0 |
| riverwood_walk | HARDWARE | 864 | 16.72 | 16.68 | 16.83 | 17.19 | 21.06 | 33.63 | 7.471 | 9.579 | 325 | 140834 | 87 | 274 | 21.7/54.0/0.9 | 17 | 0 | 2 | 16.72 / 17.19 / 33.63 | 2 |
| riverwood_whiterun_flythrough | HARDWARE | 1621 | 16.72 | 16.68 | 17.12 | 17.56 | 21.39 | 33.30 | 7.749 | 10.776 | 403 | 134866 | 105 | 305 | 23.5/61.5/2.0 | 82 | 0 | 4 | 16.72 / 17.56 / 33.36 | 4 |
| whiterun_city | HARDWARE | 1441 | 16.73 | 16.68 | 16.89 | 17.49 | 22.44 | 33.32 | 9.583 | 11.864 | 431 | 158198 | 115 | 403 | 32.9/55.2/1.0 | 5 | 0 | 4 | 16.73 / 17.49 / 33.33 | 4 |
| whiterun_plains_vista | HARDWARE | 1201 | 16.68 | 16.68 | 16.76 | 16.80 | 16.82 | 16.89 | 4.818 | 6.007 | 236 | 120841 | 43 | 191 | 16.4/34.8/0.8 | 0 | 0 | 0 | 16.68 / 16.80 / 16.91 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
