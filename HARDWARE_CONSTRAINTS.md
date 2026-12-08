# PS Vita hardware constraints

Owners: research agent (G) + platform agent (C).

Every row has one label:

- **real** — measured on a physical Vita (raw log cited);
- **documented** — stated by an SDK header, reference or third-party source, not measured by us;
- **emulator** — Vita3K; correctness only, never capacity or speed.

Source shorthands: `MM:` = `~/MoreMem-Vita` (local memory probe with handheld logs, retail unit
reporting firmware 3.65/3.73), `SV:` = `~/Skyrim-Vita`, `gxm.h` etc. =
`~/vitasdk/arm-vita-eabi/include/psp2/`.

## CPU and GPU

| Item | Value | Label | Source |
|---|---|---|---|
| CPU | quad-core ARM Cortex-A9 MPCore, up to 500 MHz | documented | https://www.copetti.org/writings/consoles/playstation-vita |
| Cores usable by an app | 3 (`SCE_KERNEL_CPU_MASK_USER_0..2`) | documented | `kernel/cpu.h:17-23` |
| Clocks accepted via `scePower*` | ARM 444, bus 222, GPU 222, crossbar 166 MHz | real | `SV:local/realvita_err_1.txt:7` |
| 500 MHz ARM | seen once; needs a plugin, do not assume | real | `SV:local/realvita_err_3.txt:5` |
| GPU | PowerVR SGX543MP4+, tile-based deferred renderer | documented | copetti article above |
| GPU tile | 32×32 pixels | documented | `gxm.h:1290-1293` |
| Shader throughput | ≈3.5 G USSE instructions/s at 222 MHz | documented (estimate) | `SV:DECISIONS.md` D-025 |

## Memory budgets

| Item | Value | Label | Source |
|---|---|---|---|
| Physical | 512 MiB MAIN + 128 MiB CDRAM | documented | `MM:evidence/retail-3.65-memory-budget.md` |
| Game MAIN, default mode | 256 MiB | documented; layout seen on hardware | same file (partition table); https://vita-rust.github.io/book/dev/mem.html |
| Game CDRAM / PHYCONT / CDLG | 112 / 26 / ~8-9 MiB | documented; PHYCONT 26 MiB seen free on hardware | same two sources |
| Free pools after init (probe app: 128 MiB newlib block, GXM with 16 MiB parameter buffer, 4 MiB display, audio) | MAIN 120 MiB, PHYCONT 26 MiB, CDRAM 92 MiB | real | `MM:evidence/vita-default-fd2040eeae75-9f946940.log:6` (bytes 125829120 / 27262976 / 96468992) |
| Simultaneously allocated and verified (default mode, GXM initialised with 16 MiB parameter buffer) | MAIN 107 MiB (+128 MiB heap block), PHYCONT 24, CDLG 1 sample, CDRAM 80 MiB | real | `MM:evidence/README.md` "retained" run; same log |
| Largest single block, same run | MAIN 107 MiB | real | `MM:evidence/README.md` |
| newlib heap | reserved as one MAIN block at startup (VitaSDK default 128 MiB); size it with `_newlib_heap_size_user` | real | `MM:PROGRESS.md:37` |
| Extended mode `ATTRIBUTE2=12` | MAIN budget 365 MiB (+109) | documented | https://vita-rust.github.io/book/dev/mem.html |
| Other extended steps | +29 / +77 MiB; larger modes stop other apps and the browser overlay | documented | https://docs.unity3d.com/550/Documentation/ScriptReference/PlayerSettings.PSVita-memoryExpansionMode.html (retail SDK wording) |
| `ATTRIBUTE2=12` on a physical unit | free user 304 MiB at startup, with a ~40 MiB program already loaded | real | `SV:CMakeLists.txt:105-106`, `SV:local/realvita_err_1.txt:8` (value before the DMR step) |
| Extended modes measured with this engine | **not yet** | — | probe task T-C2 |
| DMR kernel plugin | budget up to 381 MiB | real (SV), plugin required, do not depend on it | `SV:DECISIONS.md` D-028, D-052 |
| Same app after its GPU pools (`ATTRIBUTE2=12` + 16 MiB DMR) | free user 305 MiB, CDRAM 1 MiB, PHYCONT 14 MiB | real | `SV:local/realvita_err_1.txt:8-11` |
| Vita3K memory | overstates capacity: default build held 239 MiB MAIN (real: 107); arena 332 vs 293 MiB | emulator vs real | `MM:evidence/README.md`; `SV:PROGRESS.md` |
| Allocation granularity | CDRAM 256 KiB, PHYCONT 1 MiB, main 4 KiB | documented | vitaGL `utils/mem_utils.c:423-517` |
| Uncached main mapping | limited; vitaGL caps its uncached pool at 200 MiB | documented | vitaGL `utils/mem_utils.c:441-443` |
| Per-budget total/free queries | fail `0x80020012` (development mode only) on retail; use free-size queries | real | `MM:evidence/vita-default-fd2040eeae75-9f946940.log:7-8` |

**Planning figure:** keep the default mode within 256 MiB MAIN (code, heap and all pools allocated
from it), about 110 MiB of CDRAM and 24 MiB of PHYCONT. `ATTRIBUTE2=12` has been seen working on
hardware (above) and adds about 109 MiB of MAIN at the cost of closing other apps; verify it with our
own probe before depending on it.

## GXM limits

| Item | Value | Label | Source |
|---|---|---|---|
| Max texture dimension | 4096 (12-bit width-1/height-1 fields) | documented | vitaGL `utils/gxm_utils.h:155-161` |
| Vertex attributes / streams | 16 / 16 | documented | `gxm.h:1285-1286` |
| Texture units / uniform buffers | 16 / 14 | documented | `gxm.h:1287-1288` |
| Alignment: colour / texture / depth-stencil / palette | 4 / 16 / 16 / 64 B | documented | `gxm.h:1295-1298` |
| Default parameter buffer | 16 MiB | documented | `gxm.h:1223` |
| Default rings: VDM / vertex / fragment / fragment USSE | 128 KiB / 2 MiB / 512 KiB / 16 KiB | documented | `gxm.h:1224-1227` |
| Parameter buffer pressure | ~200k triangles/frame approached 16 MiB (partial renders) | documented (third-party report) | OpenSKY `engine/src/main.c:1585` |
| Parameter buffer 256 KiB request | `sceGxmInitialize` failed `0x805b0017` (cause not confirmed) | real | `MM:evidence/README.md` |
| Temp registers on Vita3K | shaders above ~80 temps miscompile | emulator | `~/vita-pbr-demo/README.md:79` |

## Texture formats

| Item | Value | Label | Source |
|---|---|---|---|
| Compressed | UBC1-5 (DXT/BC), PVRT 2/4, PVRTII 2/4, ETC1 (extended-format flag), SBC4/5 | documented | `gxm.h:454-504` |
| Swizzled mip sizes | tightly packed; BC1 8 B/block, BC3/5 16 B/block | documented | vitaGL `utils/gpu_utils.c:507-549` |

## Display

| Item | Value | Label | Source |
|---|---|---|---|
| Panel | 960×544 | documented | OpenSKY `main.c`, `vita-pbr-demo` render targets |
| Refresh | assume ~60 Hz vblank (30 fps = every 2nd vblank) | unverified here | no source collected; `sceDisplayWaitVblankStartMulti` paces presentation |
| Colour format | A8B8G8R8, linear display surfaces | documented | vitaGL `gxm.c:255-286` |

## Storage

| Item | Value | Label | Source |
|---|---|---|---|
| Scattered ~64 KiB reads through a compatibility layer | 2.5-8.6 MiB/s | real (lower bound; medium unknown) | `SV:local/realvita_err_4.txt:101,135`, `err_5.txt:91,124` |
| 64 KiB read + seek | ~7.7 ms | real | `SV:PROGRESS.md` |
| Sequential large-read throughput | **not measured** | — | needed from a platform benchmark |
| Directory lookup | slow with thousands of files; use archives | documented (third-party report) | OpenSKY `converter/pack_archives.py` docstring |

## Behaviour traps (real hardware)

| Trap | Source |
|---|---|
| AudioOut sample count must be a multiple of 64 (`0x80260006`) | `SV:DECISIONS.md` D-053; `MM:evidence/README.md` |
| Suspend/resume produces large clock jumps | `SV:PROGRESS.md`; `MM:evidence/README.md` |
| newlib condition variables lose wakeups | `SV:DECISIONS.md` D-029, D-057 |
| Display, GXM transfers, audio and file reads survive one power-button sleep/wake | `MM:evidence/README.md` |

## Measured on hardware 2026-12-08 (HARDWARE, calibration microbenchmarks)

Vita model code 0x10000 (not PS TV), firmware 3.73, clocks 444/222/222/166 MHz, battery 92% not charging.
Source: Vita HW Calibration 0.2.0 (Vita3K-hwsim repo), raw `bench/hardware/hwcal_20261208_121658.json`.
Microbenchmarks only (synthetic scenes, 960x544 = 522,240 px per layer), not the engine. Per-layer GPU costs
are slopes between the 1- and 16-layer runs; GXM periods are pipelined scene periods. The file also holds a
second GPU pass at scaled clocks (333/222/166/111, t > 608 s): not used in this table.

| Item | Measured | Engine implication |
|---|---|---|
| CPU submit per draw (draw only / + uniform setdata / + memcpy uniform) | 0.45 / 1.71 / 1.04 us | ~1,100 draws ~= 1.1-1.9 ms CPU; prefer memcpy'd uniform blocks over per-draw setdata |
| CPU submit per texture switch / fragment-program switch (incl. draw) | 2.49 / 2.46 us | ~600-800 binds ~= 1.5-2 ms CPU: E4's bind reductions matter on hardware |
| GPU, tiny draws (100 / 1,000 / 4,000 per scene) | 0.61 / 1.81 / 6.91 ms period | ~1.7 us per draw, CPU-submit bound |
| Opaque full-screen layer, no depth / depth any order | ~30 us each (747 us -> 1,191 us for 1 -> 16) | HSR removes opaque overdraw: draw order is irrelevant for opaque |
| Alpha-blend full-screen layer | ~485 us each | ~16x opaque |
| **Alpha-test (discard) full-screen layer** | ~446 us each (1,495 us at 1 layer) | **as expensive as blending**: foliage/grass/hair cutouts are the fill risk |
| Textured opaque layer (same depth) | ~29 us each | |
| Fragment ALU, full screen, 4 / 16 / 64 MAD (half / float) | 1.84 / 5.73 / 21.6 ms; 1.75 / 5.31 / 19.7 ms | ~0.3 ms per MAD per screen; half precision is NOT faster |
| Texture sampling 1:1, RGBA8 / UBC1 / UBC3 / PVRT4 | 1.65 / 1.32 / 1.34 / 1.32 ms | compressed ~20% cheaper |
| **Minify 4x without mips** RGBA8 swizzled / linear / UBC1 vs with mips | 12.6 / 8.7 / 1.97 ms vs 1.61 / 1.33 ms | every texture must be mipmapped |
| 2048^2 RGBA8 minify 2x, texture in CDRAM vs main | 12.6 vs 21.1 ms | textures in CDRAM where possible |
| Triangles: 4 x 124k small tris (f32 or s16f16), culled or not | ~5.5 ms (~11 ns/tri) | ~600k tris ~= 6.6 ms GPU vertex; cull before submit |
| Same with VB in main memory | 7.2 ms (+31%) | vertex buffers in CDRAM |
| VS: basic / 8 / 32 / 128 MAD; 4-weight skinning 32 bones | 5.5 / 5.6 / 11.4 / 38.6 ms; 13.4 ms (2.4x basic) | skin only what is visible/near |
| Depth buffer: on-chip / force store / force load+store (4 layers) | 0.82 / 1.91 / 3.28 ms | never store depth across scenes |
| Scene (render target) overhead, full RT pipelined | ~0.52 ms per scene; empty scene wall 0.73 ms | minimise scenes per frame |
| endScene -> finish/notification | ~0.77 ms | |
| CPU: int add / mul latency, VFP add / div latency, branch mispredict | 2.3 / 9.2, 11.5 / 36 ns, ~15 ns | |
| CPU memory latency (pointer chase) L1 <= 32 KiB / L2 to ~1 MiB / DRAM | ~9 / ~56 / ~250-280 ns | cache-friendly layouts (SoA, compact nodes) matter |
| memcpy main cached 1 MiB / 8 MiB | 599 / 220 MB/s | |
| lwmutex uncontended / SceUID mutex / sema signal+wait | 0.29 / 11.4 / 8.9 us | use lwmutex in hot paths |
| sceKernelDelayThread(1 us) | ~396 us | never sleep for short waits |
| zlib / lz4 decompress (64 KiB chunks) | 21.6 / 31.5 MB/s output | decompression is CPU-expensive: prefer in-place payloads |

### Calibration 0.3.0 (HARDWARE, 2026-12-08 13:47, same Vita; raw bench/hardware/hwcal_20261208_134710.json)

| Item | Measured | Engine implication |
|---|---|---|
| **Storage sequential read (ux0 memory card), 4 / 16 / 64 / 256 / 1024 KiB requests** | **7.0 / 9.0 / 10.9 / 11.9 / 12.0 MB/s** | streaming is storage-bound: ~12 MB/s ceiling, a 1 MB texture costs ~85 ms of read time |
| Storage random read 4 / 16 / 64 / 256 / 1024 KiB | 3.3 / 3.4 / 6.8 / 22.7 / 87.9 ms | ~3.3 ms fixed per random request: coalesce reads, avoid many small ones |
| Small file open+close / getstat / first 4 KiB read | 0.68 / 0.31 / 15.9 ms | never open per-asset files: keep paks open (already the design) |
| Async read while computing | 9.8 MB/s, main-thread compute keeps 98% | IO thread does not hurt the game thread |
| Stream payloads 20-500 KiB | 29 ms latency, 113 us per KiB | ~8.8 MB/s effective for typical asset sizes |
| **Triangles, shuffled index order vs cache-friendly order** | **15.9 vs 5.5 ms** (2.9x) | vertex-cache order of index buffers matters a lot: optimise mesh index order offline |
| VS 32 MAD, shuffled vs ordered | 32.6 vs 11.4 ms | same effect with heavier vertex shaders |
| **VS + FS in the same draws: vs128+fs64 / vs32+fs16 / vs128+fs16** | **60.3 / 17.1 / 44.4 ms** vs sums of the separate runs 60.2 / 16.7 / 44.3 ms | **vertex and fragment work do NOT overlap**: GPU frame time ~= vertex time + fragment time |
| Large full-screen triangles, 64 / 256 draws | 3.5 / 14.1 ms (~55 us per full-screen draw) | |
| CPU NEON read bandwidth, main cached 8 KiB / 128 KiB / 1 MiB / 8 MiB working set | 2,309 / 590 / 578 / 131 MB/s; CDRAM 108 MB/s | CPU reads from CDRAM are slow: never read GPU buffers back on the CPU |

## Still to measure (needs a physical Vita)

Free pools with
`ATTRIBUTE2=12` in the engine; engine route frame times (T-P1).

## Agent C measurements (Vita3K = EMULATOR; R = retail 3.65 results from ~/MoreMem-Vita, not re-run)
| Item | Documented/reported | Vita3K (EMULATOR) |
|---|---|---|
| User memory, ATTRIBUTE2=0 | 256 MiB (R) | 254 MiB |
| User memory, ATTRIBUTE2=12 | ~365 MiB (D) | 363 MiB |
| CDRAM for game | 112 of 128 MiB (R) | 112 MiB reported, limit not enforced |
| Phycont | 26 MiB (R) | 26 MiB reported, not enforced |
| Core 3 | OS-reserved (D) | thread create refused 0x80028025 |
| Cores 0-2 | usable (D) | OK |
| Clocks CPU/GPU/bus/xbar | 444/222/222/166 MHz (D) | read back same |
Probe: bench/platform (osk_probe.vpk). Real-hardware run outstanding.
