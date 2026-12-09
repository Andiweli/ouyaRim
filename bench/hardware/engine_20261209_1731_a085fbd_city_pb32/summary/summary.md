# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1731_a085fbd_city_pb32/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| whiterun_city | HARDWARE | 721 | 33.37 | 33.37 | 33.41 | 33.43 | 33.55 | 33.91 | 14.124 | 19.278 | 819 | 476174 | 163 | 500 | 40.8/40.5/0.4 | 0 | 0 | 0 | 33.37 / 33.43 / 33.91 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
