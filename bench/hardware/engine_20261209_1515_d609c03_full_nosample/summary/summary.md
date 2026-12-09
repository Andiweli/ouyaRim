# Benchmark summary (/Users/jwalr/OpenSK-Vita/bench/hardware/engine_20261209_1515_d609c03_full_nosample/summary)

| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| eastmarch_gallop | HARDWARE | 991 | 33.37 | 33.37 | 33.40 | 33.43 | 33.63 | 33.95 | 12.565 | 18.011 | 460 | 298912 | 92 | 365 | 31.0/52.0/5.0 | 0 | 0 | 0 | 33.37 / 33.43 / 33.95 | 0 |
| riften_city_flyover | HARDWARE | 841 | 33.37 | 33.37 | 33.40 | 33.41 | 34.12 | 38.79 | 11.071 | 16.890 | 575 | 310438 | 91 | 339 | 28.9/51.8/0.7 | 0 | 0 | 0 | 33.37 / 33.41 / 38.79 | 0 |
| solitude_approach | HARDWARE | 931 | 33.37 | 33.37 | 33.41 | 33.43 | 33.57 | 33.92 | 12.244 | 19.292 | 393 | 306879 | 61 | 387 | 35.6/50.9/5.0 | 11 | 0 | 0 | 33.37 / 33.43 / 33.92 | 0 |

Unsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). Use the unsampled columns for frame pacing on runs with GPU timing on.

HOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.
