# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261208_1643_a4bf0af/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 45.38 | 42.15 | 66.74 | 136.10 | 138.88 | 142.09 | 21.927 | 41.443 | 1578 | 623504 | 37 | 528 | 28.4/47.0/2.7 | 5 | 0 | 44 |
| riverwood_bridge_idle | HARDWARE | 901 | 41.68 | 33.39 | 50.08 | 136.06 | 136.22 | 136.61 | 16.707 | 20.208 | 1813 | 716225 | 44 | 710 | 28.4/47.9/2.7 | 0 | 0 | 36 |
| riverwood_interior | HARDWARE | 661 | 33.70 | 33.37 | 33.40 | 84.18 | 84.90 | 86.78 | 4.315 | 5.466 | 269 | 65368 | 19 | 129 | 29.4/52.0/2.7 | 0 | 0 | 22 |
| riverwood_walk | HARDWARE | 421 | 40.66 | 33.37 | 66.73 | 130.57 | 139.60 | 157.03 | 12.003 | 17.631 | 1166 | 547976 | 26 | 508 | 25.4/52.0/2.7 | 0 | 0 | 63 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 37.77 | 33.37 | 50.08 | 123.71 | 133.63 | 156.94 | 17.766 | 40.057 | 1502 | 504927 | 87 | 636 | 29.6/52.0/4.3 | 2 | 0 | 48 |
| whiterun_plains_vista | HARDWARE | 601 | 40.70 | 35.72 | 59.31 | 118.69 | 134.11 | 141.54 | 23.391 | 50.658 | 1757 | 520712 | 45 | 664 | 25.7/51.9/4.3 | 0 | 0 | 44 |

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
