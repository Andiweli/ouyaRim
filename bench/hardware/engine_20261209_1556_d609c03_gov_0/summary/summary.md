# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1556_d609c03_gov_0/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 36.17 | 33.37 | 66.71 | 66.74 | 66.75 | 66.77 | 18.274 | 26.049 | 1011 | 524575 | 213 | 591 | 37.4/47.4/2.7 | 9 | 0 | 50 | 36.17 / 66.74 / 66.77 | 50 |
| riverwood_bridge_idle | HARDWARE | 901 | 33.37 | 33.37 | 33.40 | 33.41 | 34.35 | 41.73 | 14.107 | 14.955 | 860 | 479710 | 193 | 720 | 34.1/48.6/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 41.73 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.37 | 33.37 | 33.40 | 33.41 | 33.55 | 33.89 | 5.052 | 6.586 | 259 | 58368 | 32 | 145 | 17.9/52.0/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 33.89 | 0 |
| riverwood_walk | HARDWARE | 421 | 33.37 | 33.37 | 33.40 | 33.41 | 33.50 | 33.84 | 14.022 | 19.062 | 769 | 458682 | 176 | 560 | 34.9/50.3/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 33.84 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 36.16 | 33.37 | 50.05 | 50.09 | 59.96 | 66.77 | 16.352 | 22.179 | 922 | 457157 | 248 | 682 | 35.4/52.0/4.3 | 2 | 0 | 47 | 36.16 / 50.09 / 66.77 | 47 |
| whiterun_city | HARDWARE | 721 | 35.68 | 33.37 | 66.70 | 83.42 | 83.44 | 83.45 | 16.353 | 32.692 | 838 | 468835 | 179 | 512 | 39.9/44.4/0.4 | 0 | 0 | 37 | 35.68 / 83.42 / 83.45 | 37 |
| whiterun_plains_vista | HARDWARE | 601 | 33.37 | 33.37 | 33.40 | 33.40 | 33.55 | 33.91 | 9.230 | 10.521 | 621 | 421005 | 106 | 576 | 26.6/32.0/3.6 | 0 | 0 | 0 | 33.37 / 33.40 / 33.91 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
