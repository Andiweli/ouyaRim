# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1734_a085fbd_fly_shots/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_whiterun_flythrough | HARDWARE | 811 | 140.77 | 33.37 | 50.08 | 3601.57 | 3811.43 | 4186.29 | 15.232 | 20.494 | 870 | 442338 | 242 | 661 | 36.8/51.8/4.0 | 0 | 0 | 59 | 140.77 / 3601.57 / 4186.29 | 59 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
