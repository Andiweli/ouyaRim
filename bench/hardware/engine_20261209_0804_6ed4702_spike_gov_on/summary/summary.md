# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_0804_6ed4702_spike_gov_on/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_approach | HARDWARE | 661 | 34.98 | 33.37 | 40.49 | 107.04 | 110.54 | 112.80 | 15.981 | 22.456 | 1305 | 467903 | 34 | 484 | 26.5/45.2/2.7 | 1 | 0 | 23 | 32.57 / 44.53 / 52.20 | 2 |
| riverwood_bridge_idle | HARDWARE | 901 | 34.50 | 33.37 | 33.40 | 100.97 | 101.07 | 101.52 | 13.734 | 14.469 | 1140 | 468199 | 36 | 641 | 26.5/46.2/2.7 | 0 | 0 | 30 | 32.22 / 33.41 / 45.24 | 0 |
| riverwood_interior | HARDWARE | 661 | 33.59 | 33.37 | 33.41 | 83.72 | 84.41 | 85.76 | 4.704 | 6.354 | 269 | 58405 | 19 | 129 | 24.8/52.0/2.7 | 0 | 0 | 22 | 31.90 / 33.41 / 33.96 | 0 |
| riverwood_walk | HARDWARE | 421 | 34.32 | 33.37 | 33.41 | 101.18 | 101.74 | 102.80 | 13.321 | 17.309 | 1051 | 415879 | 27 | 493 | 23.7/51.9/2.7 | 0 | 0 | 14 | 32.15 / 33.97 / 46.16 | 0 |
| riverwood_whiterun_flythrough | HARDWARE | 811 | 35.05 | 33.37 | 50.05 | 102.06 | 106.65 | 123.14 | 15.621 | 20.825 | 1297 | 372469 | 84 | 601 | 28.4/52.1/4.3 | 0 | 0 | 39 | 32.84 / 50.05 / 66.78 | 15 |
| whiterun_plains_vista | HARDWARE | 601 | 34.06 | 33.37 | 33.41 | 95.44 | 95.66 | 95.79 | 8.857 | 9.963 | 736 | 380347 | 33 | 528 | 24.0/52.0/4.3 | 0 | 0 | 22 | 32.02 / 33.91 / 50.08 | 3 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
