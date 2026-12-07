# OpenSK-Vita architecture

A new, Vita-first engine that runs Skyrim content converted offline from the user's own install.
It is NOT a port of the Creation Engine (cf. ~/Skyrim-Vita, an x86 static recompiler of TESV.exe),
and it does NOT inherit OpenSKY's architecture (see docs/audit/).

## Pillars
1. **Offline does the heavy lifting.** `oskc` (desktop, C++17) turns BSA/ESM/NIF/DDS into GPU-ready
   payloads in OSKP archives. The Vita reads a payload with one `sceIoRead` into GPU-mapped memory and
   uses it in place: no parsing, no per-vertex conversion, no texture transcoding, no swizzling at runtime.
2. **Native SceGxm only.** No vitaGL/GL/GLES/SDL graphics; enforced by `scripts/check_no_gl.sh`
   (build target `check_no_gl`). Shaders are Cg compiled OFFLINE to GXP with psp2cgc (user-supplied Sony
   tool under Wine, `scripts/psp2cgc.sh`); GXP binaries are build products, never committed.
3. **Budgets first.** Every subsystem allocates from a tagged budget (engine/core/mem.h). No general
   heap traffic in the frame loop; frame allocator for transient data; generation handles, no raw pointers
   across subsystem boundaries.
4. **Measure.** Profiler zones + render stats exported to CSV/JSON; every optimisation follows
   Hypothesis → Implementation → Test → Measurement → Decision (BENCHMARK_RESULTS.md). Vita3K numbers
   prove correctness only; performance decisions need real-Vita numbers.

## Language & build
- Runtime: C11, `-O2 -mcpu=cortex-a9 -mfpu=neon -mthumb`, gc-sections. No C++ runtime on Vita.
- Host: same engine modules (minus gfx) compile for macOS for tests; converter is C++17.
- `cmake --preset host && cmake --build --preset host && ctest --preset host`
- `cmake --preset vita && cmake --build --preset vita` → `build/vita/engine/app/OpenSKVita.vpk`

## Module map (include root = `engine/`, shared formats = `shared/include/osk/`)
| Module | Purpose | Vita-only |
|---|---|---|
| `shared/include/osk` | On-disk format contracts (pak, mesh, texture, world, keys) | no |
| `engine/common` | Runtime contracts: GPU API table, draw lists, frame view, render stats | no |
| `engine/core` | Allocators, budgets, handles, jobs, profiler, logging, math (NEON) | no |
| `engine/platform` | Vita/host: threads, files, input, time, memblocks, power/clocks | split |
| `engine/asset` | Pak mount, async streaming, residency, GPU upload via `OskGpuApi` | no |
| `engine/world` | Cells, grid streaming, spatial DB, visibility, LOD → `OskDrawList` | no |
| `engine/game` | Entities, records, player controller, camera, collision | no |
| `engine/gfx` | SceGxm renderer: memory, programs, targets, sync, submission | yes |
| `engine/shaders` | Cg sources → GXP (offline) + shader ABI | yes |
| `engine/app` | Integration executable / frame scheduler | split |
| `tools/oskc` | Desktop asset compiler | host |
| `tests`, `bench` | Host tests, benchmark tooling and result comparison | host |

## Frame model (initial)
Main thread (core 0): input → game/sim → world visibility → build draw list → gfx submit.
IO thread (core 1): pak reads into GPU-visible memory. Worker(s) (cores 1–2): jobs (culling, animation,
skinning when profiles justify). Core 3 is reserved by the OS. The CPU builds frame N+1 while the GPU
renders frame N; no `sceGxmFinish` in the frame loop; resource frees are deferred by frame fences.

## Key decisions (append-only; D-numbered)
- D-001 LE (Skyrim 2011, BSA v104, NIF 20.2.0.7/bsver 83) is the primary content target; SE (BSA v105/LZ4,
  BSTriShape) is a later converter extension.
- D-002 Textures stay in their source block compression (DXT1/3/5 → GXM UBC1/2/3), swizzled offline.
  No runtime transcoding. Per-class max size and mip-tail streaming control memory.
- D-003 Static vertex format 20 B (s16 pos quantised per mesh, s8 normal, f16 uv, u8 colour);
  24 B with tangent when normal mapped. u16 indices, triangle lists, cache optimised offline.
- D-004 Terrain = per-quadrant 17×17 grids with base + 4 strongest layers as splat weights; distant land
  uses Skyrim's own LOD meshes (.btr/.bto) and LOD textures, converted offline.
- D-005 Every reference carries a converter-computed 3×4 world matrix; runtime never re-derives Euler order.
- D-006 Matrices are row-major acting on column vectors; Cg uses `mul(M, v)`.
- D-007 Clip space: D3D-style z in [0, w] (Skyrim's fog formula uses it); camera sets depth_zero_to_one, gfx viewport maps 0..1.
- D-008 Shader uniform model (E): per-frame block (buffer 0), per-material block built at mesh creation (buffer 1), per-draw only the camera-relative 3x4 model matrix.
- D-009 Extended environment in OskFrameView (lead, 2026-12-08): engine/env fills fog near colour/power/max, ambient
  matrix, grade, sky rows, sun disc, 2 cloud layers (env_valid = 1); gfx falls back to flat fields when 0. Point
  lights (4) travel in the same view. Skinned draws carry a per-submesh palette pointer (OskDrawItem.bones).
