# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_0811_6ed4702_spike_grass_whole/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 34.98 | 33.37 | 40.76 | 107.03 | 110.64 | 112.99 | 15.990 | 22.309 | 1304 | 467183 | 34 | 484 | 26.5/45.3/2.7 | 2 | 0 | 25 | 32.57 / 43.87 / 51.30 | 3 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.50 | 33.37 | 33.41 | 101.03 | 101.17 | 101.69 | 13.728 | 14.435 | 1140 | 469501 | 36 | 640 | 26.5/46.3/2.7 | 0 | 0 | 30 | 32.22 / 33.41 / 45.05 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.62 | 33.37 | 33.40 | 83.61 | 84.46 | 86.14 | 4.614 | 6.038 | 269 | 58395 | 19 | 129 | 24.8/52.0/2.7 | 0 | 0 | 22 | 31.93 / 33.41 / 33.88 | 0 |
| riverwood_walk | HARDWARE | 421 | 34.32 | 33.37 | 33.41 | 101.39 | 101.95 | 102.73 | 13.355 | 17.368 | 1051 | 415989 | 27 | 494 | 23.7/52.0/2.7 | 0 | 0 | 14 | 32.15 / 33.87 / 42.67 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 35.01 | 33.37 | 50.05 | 102.22 | 106.40 | 122.60 | 15.521 | 21.207 | 1298 | 372822 | 84 | 600 | 28.4/52.1/4.3 | 0 | 0 | 40 | 32.80 / 50.05 / 50.12 | 14 |
| whiterun_plains_vista | HARDWARE | 601 | 34.14 | 33.37 | 33.41 | 94.99 | 95.71 | 96.01 | 8.850 | 9.978 | 736 | 380347 | 33 | 527 | 23.9/51.9/4.3 | 0 | 0 | 22 | 32.10 / 50.01 / 50.09 | 2 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
