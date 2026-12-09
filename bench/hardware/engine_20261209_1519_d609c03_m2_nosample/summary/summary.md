# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1519_d609c03_m2_nosample/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 881 | 25.03 | 27.33 | 33.39 | 33.41 | 33.52 | 33.90 | 14.691 | 19.512 | 696 | 335773 | 183 | 479 | 36.9/50.4/2.7 | 21 | 0 | 0 | 25.03 / 33.41 / 33.90 | 0 |
| riverwood_bridge_idle | HARDWARE | 1201 | 25.03 | 26.09 | 33.40 | 33.41 | 34.16 | 37.81 | 12.835 | 13.573 | 717 | 353885 | 160 | 683 | 32.6/50.3/2.7 | 0 | 0 | 1 | 25.03 / 33.41 / 41.74 | 1 |
| riverwood_interior | HARDWARE | 597 | 25.04 | 33.31 | 33.40 | 33.41 | 33.57 | 33.88 | 5.264 | 6.442 | 263 | 58017 | 35 | 137 | 17.8/52.0/2.7 | 0 | 0 | 0 | 25.04 / 33.41 / 33.88 | 0 |
| riverwood_walk | HARDWARE | 561 | 25.01 | 22.61 | 33.40 | 33.41 | 34.36 | 38.68 | 12.813 | 17.098 | 634 | 316125 | 144 | 541 | 32.8/51.5/2.7 | 0 | 0 | 1 | 25.01 / 33.41 / 38.68 | 1 |
| riverwood_whiterun_flythrough | HARDWARE | 1081 | 25.05 | 27.27 | 33.40 | 33.41 | 35.57 | 44.43 | 13.968 | 18.822 | 714 | 307748 | 199 | 597 | 33.6/52.0/3.7 | 2 | 0 | 1 | 25.05 / 33.41 / 50.05 | 1 |
| whiterun_city | HARDWARE | 961 | 25.16 | 28.31 | 33.40 | 33.42 | 43.44 | 49.00 | 14.049 | 19.166 | 715 | 336327 | 141 | 445 | 40.2/44.5/0.4 | 0 | 0 | 7 | 25.16 / 33.42 / 49.00 | 7 |
| whiterun_plains_vista | HARDWARE | 801 | 25.04 | 33.30 | 33.40 | 33.41 | 34.09 | 38.48 | 7.782 | 8.971 | 466 | 309262 | 100 | 336 | 28.6/32.8/2.4 | 0 | 0 | 0 | 25.04 / 33.41 / 38.48 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
