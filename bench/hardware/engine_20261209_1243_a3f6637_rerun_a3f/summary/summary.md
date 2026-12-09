# Benchmark summary (/private/tmp/claude-501/-Users-jwalr-OpenSK-Vita/984d072f-9fb5-49bb-89e0-5ce3ea2de502/scratchpad/wt_a3f/bench/hardware/engine_20261209_1243_a3f6637_rerun_a3f/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 35.70 | 33.37 | 50.06 | 106.44 | 112.80 | 128.96 | 16.175 | 22.491 | 831 | 520375 | 181 | 502 | 31.8/50.0/2.7 | 14 | 0 | 35 | 33.28 / 50.10 / 66.76 | 14 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.53 | 33.37 | 33.42 | 101.31 | 101.39 | 101.55 | 13.087 | 13.991 | 787 | 502122 | 161 | 637 | 31.8/50.6/2.7 | 0 | 0 | 30 | 32.24 / 33.46 / 50.04 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.77 | 33.37 | 33.42 | 87.91 | 88.55 | 89.45 | 4.917 | 6.291 | 259 | 58255 | 28 | 133 | 19.7/52.0/2.7 | 0 | 0 | 22 | 31.99 / 33.43 / 33.90 | 0 |
| riverwood_walk | HARDWARE | 421 | 34.75 | 33.37 | 48.51 | 100.33 | 102.70 | 105.43 | 12.899 | 16.418 | 699 | 457978 | 149 | 508 | 30.9/52.0/2.7 | 0 | 0 | 15 | 32.55 / 50.02 / 50.09 | 1 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 37.62 | 33.37 | 50.09 | 104.96 | 120.45 | 143.57 | 14.944 | 20.221 | 817 | 443385 | 221 | 614 | 31.0/53.6/4.3 | 1 | 0 | 59 | 35.29 / 66.65 / 66.74 | 32 |
| whiterun_plains_vista | HARDWARE | 601 | 34.42 | 33.37 | 47.42 | 98.53 | 98.94 | 99.17 | 8.897 | 10.105 | 607 | 453070 | 87 | 545 | 28.6/51.9/4.3 | 0 | 0 | 23 | 32.25 / 50.04 / 50.08 | 3 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
