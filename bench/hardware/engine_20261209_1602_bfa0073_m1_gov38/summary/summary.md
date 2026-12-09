# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1602_bfa0073_m1_gov38/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 33.37 | 33.37 | 33.40 | 33.43 | 33.58 | 33.91 | 16.711 | 22.953 | 866 | 485323 | 205 | 563 | 37.8/47.6/2.7 | 7 | 0 | 0 | 33.37 / 33.43 / 33.91 | 0 |
| riverwood_bridge_idle | HARDWARE | 901 | 33.37 | 33.37 | 33.40 | 33.41 | 34.35 | 41.77 | 14.357 | 15.089 | 864 | 475451 | 192 | 710 | 34.1/48.7/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 41.77 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.37 | 33.37 | 33.40 | 33.42 | 33.56 | 33.92 | 5.055 | 6.530 | 263 | 60022 | 33 | 150 | 17.5/52.1/2.7 | 0 | 0 | 0 | 33.37 / 33.42 / 33.92 | 0 |
| riverwood_walk | HARDWARE | 421 | 33.37 | 33.37 | 33.40 | 33.41 | 33.52 | 33.92 | 14.058 | 19.567 | 756 | 449457 | 175 | 557 | 34.9/50.3/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 33.92 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 33.37 | 33.37 | 33.41 | 33.42 | 33.58 | 33.89 | 16.042 | 21.305 | 864 | 422606 | 242 | 659 | 35.4/52.0/4.3 | 5 | 0 | 0 | 33.37 / 33.42 / 33.89 | 0 |
| whiterun_city | HARDWARE | 721 | 33.37 | 33.37 | 33.40 | 33.41 | 34.19 | 38.68 | 14.790 | 20.654 | 809 | 458604 | 164 | 492 | 40.2/44.8/0.4 | 0 | 0 | 0 | 33.37 / 33.41 / 38.68 | 0 |
| whiterun_plains_vista | HARDWARE | 601 | 33.37 | 33.37 | 33.40 | 33.41 | 33.55 | 33.90 | 9.351 | 10.636 | 620 | 417439 | 106 | 572 | 26.6/31.6/3.6 | 0 | 0 | 0 | 33.37 / 33.41 / 33.90 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
