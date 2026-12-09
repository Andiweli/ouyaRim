# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1729_a085fbd_flicker/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 33.37 | 33.37 | 33.41 | 33.44 | 33.59 | 33.96 | 15.720 | 21.248 | 891 | 512787 | 216 | 576 | 39.0/46.1/2.7 | 0 | 0 | 0 | 33.37 / 33.44 / 33.96 | 0 |
| riverwood_bridge_idle | HARDWARE | 901 | 33.37 | 33.37 | 33.41 | 33.42 | 34.34 | 41.67 | 15.712 | 16.744 | 952 | 517000 | 245 | 745 | 35.6/47.4/2.7 | 0 | 0 | 0 | 33.37 / 33.42 / 41.67 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.37 | 33.37 | 33.40 | 33.41 | 33.56 | 33.92 | 4.771 | 6.181 | 263 | 59694 | 33 | 150 | 17.9/52.1/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 33.92 | 0 |
| riverwood_walk | HARDWARE | 421 | 33.37 | 33.37 | 33.41 | 33.41 | 33.52 | 33.93 | 12.942 | 17.826 | 753 | 451756 | 178 | 558 | 35.8/49.2/2.7 | 0 | 0 | 0 | 33.37 / 33.41 / 33.93 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 34.15 | 33.37 | 33.89 | 50.05 | 50.08 | 50.09 | 14.900 | 20.123 | 870 | 442477 | 246 | 662 | 36.8/51.8/4.2 | 3 | 0 | 14 | 34.15 / 50.05 / 50.09 | 14 |
| whiterun_city | HARDWARE | 721 | 33.88 | 33.37 | 33.41 | 50.05 | 72.99 | 83.45 | 13.852 | 19.244 | 818 | 476074 | 170 | 499 | 41.1/44.3/0.4 | 0 | 0 | 7 | 33.88 / 50.05 / 83.45 | 7 |
| whiterun_plains_vista | HARDWARE | 601 | 33.37 | 33.37 | 33.40 | 33.41 | 33.55 | 33.89 | 9.233 | 10.920 | 656 | 445216 | 123 | 600 | 27.2/31.4/3.6 | 0 | 0 | 0 | 33.37 / 33.41 / 33.89 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
