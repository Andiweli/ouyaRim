# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261208_2041_bea8a8c_head_full/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 40.18 | 33.37 | 75.40 | 111.32 | 135.30 | 165.84 | 21.427 | 65.054 | 1504 | 503852 | 35 | 510 | 26.5/45.1/2.7 | 1 | 0 | 125 | 37.65 / 76.00 / 77.41 | 104 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.53 | 33.37 | 33.41 | 101.33 | 101.39 | 101.53 | 11.710 | 12.401 | 1140 | 469101 | 36 | 641 | 26.5/46.1/2.7 | 0 | 0 | 31 | 32.24 / 33.41 / 50.05 | 1 |
| riverwood_interior | HARDWARE | 661 | 33.70 | 33.37 | 33.40 | 84.02 | 84.79 | 86.56 | 4.355 | 5.492 | 269 | 58504 | 19 | 129 | 24.8/52.0/2.7 | 0 | 0 | 22 | 31.99 / 33.41 / 33.90 | 0 |
| riverwood_walk | HARDWARE | 421 | 35.62 | 33.37 | 50.06 | 103.67 | 107.00 | 117.30 | 11.665 | 15.200 | 1146 | 440846 | 26 | 496 | 23.7/52.0/2.7 | 0 | 0 | 27 | 33.41 / 50.08 / 66.76 | 13 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 38.04 | 33.37 | 66.73 | 108.16 | 123.97 | 140.57 | 15.718 | 34.278 | 1444 | 412696 | 85 | 620 | 28.4/52.0/4.3 | 0 | 0 | 74 | 35.70 / 66.73 / 66.77 | 47 |
| whiterun_plains_vista | HARDWARE | 601 | 34.17 | 33.37 | 33.83 | 95.64 | 96.22 | 96.81 | 7.757 | 8.780 | 736 | 380347 | 34 | 527 | 25.1/51.9/4.3 | 0 | 0 | 24 | 32.11 / 50.02 / 50.08 | 4 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
