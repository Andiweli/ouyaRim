# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1741_a085fbd_fly_new/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| riverwood_whiterun_flythrough | HARDWARE | 811 | 33.98 | 33.37 | 33.43 | 50.05 | 50.08 | 50.09 | 15.202 | 20.711 | 869 | 442767 | 241 | 662 | 36.8/51.8/4.0 | 1 | 0 | 14 | 33.98 / 50.05 / 50.09 | 14 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
