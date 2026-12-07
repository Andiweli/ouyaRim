# Skyrim-Vita backport audit

Source: `~/Skyrim-Vita` (HEAD `753daa8`): a static recompiler of the x86 `TESV.exe` plus a D3D9 layer
over GXM (and Metal on the host). Paths are relative to that tree. It is the only source here with
**real-hardware logs**, so treat it mainly as a measurement archive.

## Size of the problem it took on

- Recompiled `.text` 38,562,986 B, `.rodata` 817,724 B, `.bss` 1,126,200 B
  (`VITA_MEMORY_BUDGET.md` §1, `VITA_BENCHMARKS.md` §3).
- 83,774 recompiled functions, 7 instructions falling back (`docs/independent-audit/EXECUTIVE_SUMMARY.md`).

About 40 MiB goes to code and static data before any game data is loaded. The build requested the
extended budget (`ATTRIBUTE2=12`, `CMakeLists.txt:105-106`), so the memory figures below are for that
mode, not the 256 MiB default.

## Real-hardware measurements

Logs `local/realvita_err_*.txt`. Storage medium (card type) is not recorded.

### Clocks and memory
| Fact | Source |
|---|---|
| ARM 444 / bus 222 / GPU 222 / xbar 166 MHz | `err_1.txt:7` |
| ARM 500 MHz on another run (overclock plugin) | `err_3.txt:5` |
| DMR budget growth +16 MiB: free user 304 → 320 MiB | `err_1.txt:8` |
| 12 MiB PHYCONT overflow pool; 89 MiB CDRAM pool | `err_1.txt:9-10` |
| after init: free user 305 MiB, CDRAM 1 MiB, PHYCONT 14 MiB | `err_1.txt:11` |
| 293 MiB guest arena on hardware vs 332 MiB in Vita3K | `err_1.txt:12`, `PROGRESS.md`, `DECISIONS.md` D-052 |
| 381 MiB is the real ceiling with DMR; Vita3K reports more free memory (336 → 344) | D-052 |

**Vita3K overstates available memory.** Budgets must come from hardware numbers.

### Storage (wall time inside the emulated `ReadFile`, so includes layer overhead)
| Volume | Time | Rate | Source |
|---|---|---|---|
| 27.4 MiB in 435 reads | 382 calls, 8563 ms | ≈3.2 MiB/s | `err_4.txt:101` |
| 11.8 MiB in 189 reads | 172 calls, 4639 ms | ≈2.5 MiB/s | `err_4.txt:135` |
| 26.7 MiB in 427 reads | 428 calls, 4677 ms | ≈5.7 MiB/s | `err_5.txt:91` |
| 25.1 MiB in 402 reads | 382 calls, 2925 ms | ≈8.6 MiB/s | `err_5.txt:124` |

`PROGRESS.md`: loading ~5 MB/s; a 64 KiB read plus seek ~7.7 ms; first frame ~27 s, main menu ~200 s.
D-050 revision: a fixed 256 KiB read-ahead on scattered 64 KiB reads made it **slower**
(~2.3 MB/s, 27 ms per read). Read-ahead only helps if the data is actually contiguous.

### CPU cost of API crossings
| Call | Cost | Source |
|---|---|---|
| `EnterCriticalSection` | 59,524 calls, 479 ms (~8 µs each) | `err_3.txt:34` |
| enter+leave critical section per 5 s profile | 2.6 s, 104k-125k calls | D-055 |
| `PeekMessageA` / `GetTickCount` | 2.15 s (187k) / 638 ms (49k) | D-055 |
| D3D9 `DrawIndexedPrimitive` | 1686 calls, 228 ms (≈135 µs per draw) | `err_5.txt`, heartbeat 260 s |
| buffer unlock | 2170 calls, 438 ms | same |
| `CreateTexture` | 35 calls, 1050 ms / 437 ms | `err_4.txt:91`, `err_5.txt:91` |
| `CreateDepthStencilSurface` | 4 calls, 148 ms | `err_4.txt:91` |

### Frame rate
- Menu, frame 154: 30.5 fps with 2 draws; 5.72 ms render thread, 32.80 ms process
  (`err_5.txt:121`); later 25.8-30.4 fps.
- Frame 6044: **15.9 fps**, worst frame 1201.6 ms, 32 draws/frame, 28.82 ms render thread,
  62.77 ms process, guest commit 225 MiB, free user 4 MiB (end of `err_5.txt`).
- Pool use (KiB): static 1149, textures 19640, targets 9472, depth 7728, buffers 881
  (`err_5.txt:130`).

## What limited it

1. **Memory.** The run ends in an out-of-memory failure
   (`err_5.txt:2222+`, "VirtualAlloc commit 101a0000 refused: past a capped reservation"). Starting a
   new game needed ~178 MiB of default heap and one hang was an address-space livelock (D-057,
   `DECISIONS.md:2141+`).
2. **Recompiled code speed.** The independent audit reports 5.4-5.8% of instructions being memory
   barriers from emulating x86 total store order globally, x87 double emulation, and missing
   `-fno-math-errno -fno-exceptions -fno-rtti` (815 KiB of unwind tables)
   (`docs/independent-audit/PERFORMANCE_AUDIT.md`).
3. **D3D9 translation overhead.** Same audit: 79.5% of the draw path (4.70 of 5.91 ms/frame, measured
   in Vita3K) is C++ bookkeeping: a 48 KiB thread-local cache (larger than the 32 KiB L1D), emulated
   TLS, `shared_ptr` atomics, no dirty flags, shader translation on first draw.
4. **Render target setup.** Linear render targets and forced depth store. D-056 attributed 27.9 ms in
   `Present` to linear targets; this was a hypothesis, never verified (D-057 left tiled targets opt-in,
   `SV_GXM_TILED_RT=1`).
5. **Vita3K misleads about performance.** It was 100% single-thread CPU bound with 0.00 ms GPU wait,
   ~27-31 fps against 309 fps headless on macOS, and its config options changed nothing.

## Hardware gotchas that apply to us

| Gotcha | Source | Module |
|---|---|---|
| `sceAudioOutOpenPort` fails `0x80260006` unless the sample count is a multiple of 64 | D-053 | platform |
| sleep/resume produces huge clock jumps (+12,274 s observed): clamp frame delta | D-053 area, `PROGRESS.md` | platform, game |
| unbuffered log writes to the card are costly | `PROGRESS.md` | core log |
| newlib condition variables lost wakeups on Vita | D-029, D-057 review | core jobs (use SceKernel primitives) |
| `std::this_thread::yield` is empty in vitasdk libstdc++ | D-057 | core |
| rear touch fires from the user's grip | `PROGRESS.md` | platform input |
| CPU access coherency for CDRAM used as ordinary memory is unverified | DECISIONS | core memory |
| `ux0` memory budget growth needs the DMR kernel plugin | D-028 | do not depend on it |

## Shader compiler (`psp2cgc`) findings (D-025, D-041, D-045)

| Problem | Workaround |
|---|---|
| vector `?:` miscompiles | branchless math or per-component |
| `step(0.0f, float4)` with a scalar edge is broken | pass a `float4` edge |
| `tex2Dproj(sampler2D, float4)` is treated as a depth compare | divide manually |
| internal error D403S on rolled loops containing if/else at `-O3` fast math | unroll |
| any `discard` defeats hidden surface removal | compile alpha test as a separate variant |

D-025 also gives a budget **estimate** (not a measurement): 16 USSE pipes ≈ 3.5 G instructions/s at
222 MHz, so ~280 instructions per fragment at 960×544 with 3× overdraw would run below 10 fps. FP16
temporaries reduced the mean fragment program from 297 to 277 instructions.

## Reusable ideas

- Pre-swizzle power-of-two textures offline so upload is a plain copy (D-054).
- Shader patcher buffer sizes that worked: 2 / 1 / 2 MiB (D-052).
- Raw per-call timing in the log made hardware problems diagnosable from a text file alone. Keep that
  in our profiler.
