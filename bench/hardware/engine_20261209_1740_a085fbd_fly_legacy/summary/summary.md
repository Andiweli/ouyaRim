# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1740_a085fbd_fly_legacy/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_whiterun_flythrough | HARDWARE | 811 | 33.98 | 33.37 | 33.42 | 50.05 | 50.06 | 50.09 | 15.260 | 20.419 | 872 | 442901 | 239 | 661 | 36.8/51.8/4.2 | 3 | 0 | 15 | 33.98 / 50.05 / 50.09 | 15 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
