# Benchmark summary (build/bench/20261208-124732-import)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_bridge_idle | HARDWARE | 901 | 43.20 | 50.02 | 50.09 | 112.73 | 116.83 | 138.34 | 8.477 | 9.251 | 1108 | 619158 | 31 | 596 | 20.6/33.8/2.7 | 13 | 0 | 30 |
| riverwood_walk | HARDWARE | 1021 | 33.43 | 33.37 | 33.41 | 56.88 | 58.15 | 62.08 | 12.110 | 12.818 | 869 | 531334 | 15 | 292 | 21.2/35.0/2.7 | 0 | 0 | 33 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 38.59 | 33.37 | 50.09 | 101.10 | 111.39 | 128.35 | 12.366 | 44.088 | 1290 | 591388 | 77 | 558 | 28.4/50.6/4.3 | 19 | 0 | 70 |
| whiterun_plains_vista | HARDWARE | 601 | 40.61 | 33.41 | 66.73 | 97.97 | 109.26 | 151.91 | 19.415 | 41.877 | 1715 | 680336 | 42 | 636 | 20.0/51.6/4.3 | 0 | 0 | 48 |

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
