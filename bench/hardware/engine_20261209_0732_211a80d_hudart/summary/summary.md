# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_0732_211a80d_hudart/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 39.90 | 33.37 | 70.48 | 111.77 | 136.79 | 166.31 | 22.544 | 59.903 | 1504 | 503630 | 35 | 510 | 26.5/45.1/2.7 | 7 | 0 | 111 | 37.34 / 70.86 / 71.72 | 89 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.50 | 33.37 | 33.41 | 101.38 | 101.45 | 101.55 | 13.088 | 13.754 | 1140 | 468859 | 36 | 632 | 26.5/46.1/2.7 | 0 | 0 | 30 | 32.20 / 33.42 / 44.98 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.72 | 33.37 | 33.40 | 84.35 | 84.97 | 86.47 | 4.485 | 5.707 | 269 | 58416 | 19 | 129 | 25.0/52.0/2.7 | 0 | 0 | 22 | 32.01 / 33.41 / 33.85 | 0 |
| riverwood_walk | HARDWARE | 421 | 35.35 | 33.37 | 50.05 | 103.11 | 106.84 | 118.36 | 13.029 | 16.832 | 1146 | 440627 | 26 | 495 | 23.7/52.0/2.7 | 0 | 0 | 27 | 33.12 / 50.07 / 50.09 | 13 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 36.64 | 33.37 | 50.08 | 107.11 | 118.67 | 151.39 | 16.729 | 32.729 | 1444 | 412993 | 85 | 619 | 28.4/52.0/4.3 | 0 | 0 | 58 | 34.31 / 50.09 / 66.76 | 38 |
| whiterun_plains_vista | HARDWARE | 601 | 34.17 | 33.37 | 33.86 | 95.79 | 96.25 | 96.71 | 8.526 | 9.699 | 736 | 380347 | 34 | 526 | 24.9/52.0/4.3 | 0 | 0 | 20 | 32.11 / 49.29 / 50.02 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
