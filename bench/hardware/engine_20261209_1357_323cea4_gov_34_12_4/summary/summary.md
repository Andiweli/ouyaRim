# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1357_323cea4_gov_34_12_4/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 34.94 | 33.37 | 40.14 | 106.44 | 107.20 | 108.02 | 16.208 | 21.562 | 796 | 490073 | 183 | 528 | 31.8/49.3/2.7 | 10 | 0 | 25 | 32.57 / 42.48 / 50.08 | 3 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.55 | 33.37 | 33.43 | 101.75 | 101.86 | 102.07 | 13.717 | 14.566 | 809 | 504402 | 178 | 687 | 31.8/49.8/2.7 | 0 | 0 | 31 | 32.25 / 33.48 / 50.07 | 1 |
| riverwood_interior | HARDWARE | 661 | 33.82 | 33.37 | 33.42 | 88.10 | 88.72 | 89.73 | 5.133 | 6.616 | 259 | 58300 | 31 | 138 | 22.4/52.0/2.7 | 0 | 0 | 22 | 32.02 / 33.44 / 33.95 | 0 |
| riverwood_walk | HARDWARE | 421 | 34.40 | 33.37 | 33.90 | 100.08 | 101.94 | 104.28 | 13.168 | 17.176 | 696 | 446590 | 152 | 538 | 30.9/52.0/2.7 | 0 | 0 | 14 | 32.20 / 41.44 / 46.99 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 34.83 | 33.37 | 49.99 | 101.32 | 105.21 | 124.33 | 14.960 | 20.181 | 785 | 419590 | 219 | 628 | 31.0/53.7/4.3 | 1 | 0 | 31 | 32.60 / 50.02 / 50.08 | 4 |
| whiterun_plains_vista | HARDWARE | 601 | 34.37 | 33.37 | 46.46 | 98.50 | 98.87 | 99.67 | 9.333 | 10.653 | 613 | 453070 | 97 | 564 | 29.8/51.8/4.3 | 0 | 0 | 21 | 32.19 / 48.76 / 50.07 | 1 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
