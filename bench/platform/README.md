# Platform probe

`cmake --preset vita && cmake --build --preset vita` builds two VPKs here, both title `OSKC00001`:

| VPK | `param.sfo` | Output in `ux0:data/opensk/` |
|---|---|---|
| `osk_probe.vpk` | `ATTRIBUTE2=12` (enlarged memory) | `probe_ext.{csv,log}` |
| `osk_probe_std.vpk` | `ATTRIBUTE2=0` | `probe_std.{csv,log}` |

It draws nothing: install, start, wait for it to exit (a few seconds in the emulator; the 32 MiB
file test takes longer on a memory card), then copy the CSV and log. It also runs an on-device
self-test of the Vita sync primitives, heap, files and profiler (`selftest,failures` must be 0).

Vita3K: unzip the VPK into `ux0/app/OSKC00001`, then
`Vita3K --frontend sdl -r OSKC00001`. It does not quit by itself; kill it after `done ok` is logged.

## Memory setting for the main app

Add before `vita_create_vpk` in `engine/app/CMakeLists.txt`:

```cmake
set(VITA_MKSFOEX_FLAGS "" CACHE STRING "vita-mksfoex flags")   # stops flags leaking between VPKs
set(VITA_MKSFOEX_FLAGS "${VITA_MKSFOEX_FLAGS} -d ATTRIBUTE2=12")
```

`osk_platform_vita` also defines a weak `_newlib_heap_size_user` of 16 MiB (newlib's default is a
128 MiB block taken at startup). An executable overrides it with its own definition.

## Results

`results/` holds Vita3K runs. **EMULATOR: these prove correctness only.** There are no
real-hardware numbers from this probe yet. Bandwidth, SIMD timing, IO throughput and job overhead
in the emulator reflect the Mac, not the Vita, and must not drive decisions. Vita3K also does not
implement `sceKernelGetCpuId` (core masks read as garbage) and does not enforce CDRAM or phycont
budgets (the `alloc,cdram_*` and `alloc,phycont_*` totals are meaningless).

| Item | Documented / reported elsewhere | This probe in Vita3K (EMULATOR) |
|---|---|---|
| User main memory, `ATTRIBUTE2=0` | 256 MiB stock game MAIN (R) | 254 MiB free and allocatable |
| User main memory, `ATTRIBUTE2=12` | +109 MiB, about 365 MiB (D) | 363 MiB free and allocatable |
| CDRAM for the game | 112 MiB of 128 MiB (R) | 112 MiB reported free; limit not enforced |
| Phycont for the game | 26 MiB (R) | 26 MiB reported free; limit not enforced |
| Core 3 (`mask 0x80000`) | system reserved (D) | refused, `0x80028025` illegal affinity mask |
| Cores 0 to 2 | usable (D) | thread creation succeeds |
| Clocks CPU/GPU/bus/xbar | 444/222/222/166 MHz settable by homebrew (D) | reads back 444/222/222/166 |
| NEON vs scalar results | must agree | transform error 0, culling mismatches 0 |

(D) = community documentation, not verified here. (R) = reported from real retail 3.65 hardware by
the earlier `~/MoreMem-Vita` project (`evidence/retail-3.65-memory-budget.md`), not re-run here.
