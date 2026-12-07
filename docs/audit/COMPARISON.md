# OpenSKY vs backport vs OpenSK-Vita

Evidence for the first two columns is in [OPENSKY_AUDIT.md](OPENSKY_AUDIT.md),
[BACKPORT_AUDIT.md](BACKPORT_AUDIT.md) and [VITAGL_GXM_NOTES.md](VITAGL_GXM_NOTES.md). The third column
is the **plan** in `ARCHITECTURE.md`; nothing in it is measured yet.

| | OpenSKY | Skyrim-Vita backport | OpenSK-Vita (planned) |
|---|---|---|---|
| Approach | hand-written engine, converted data | recompiled `TESV.exe` + D3D9 layer | new engine, converted data |
| Graphics | vitaGL | D3D9 → GXM translation | native SceGxm |
| Per static draw | 9 GL calls, vitaGL state work underneath | ≈135 µs per D3D9 draw on hardware | precompiled state, sorted draw list |
| Shaders | Cg compiled on device (`libshacccg`) | translated D3D9 bytecode | offline GXP |
| World geometry | baked per placement | original | shared meshes + 3×4 matrix per ref (D-005) |
| Textures | 128/256 px DXT, swizzled at load | original formats, partly pre-swizzled | DXT, pre-swizzled, class size caps (D-002) |
| Terrain | composited colour map + detail | original | base + 4 splat layers per quadrant (D-004) |
| Distant land | generated / MNAM | original | Skyrim `.btr`/`.bto` (D-004) |
| IO | archives; some sync reads on render thread | thousands of small reads, 2.5-8.6 MiB/s | one pak, read straight into GPU memory |
| Memory | 192 MiB heap + vitaGL pools | 38 MiB code, ran out of memory | per-class budgets |
| Gameplay | hand-written per quest | original (full) | data-driven from records |
| Fidelity | reduced | full in principle | original assets, reduced resolution |
| Main limit | content effort, GPU cost | memory and CPU | unknown: content conversion and GPU fill |

## Ten recommendations

| # | Recommendation | Evidence | Module |
|---|---|---|---|
| 1 | **Budget from hardware numbers, not Vita3K.** Default mode is 256 MiB MAIN, about 110 MiB CDRAM and 24 MiB PHYCONT, all inclusive. The ~300 MiB free seen by the backport needed `ATTRIBUTE2=12`. Vita3K lets an app hold far more MAIN than a real unit. | `HARDWARE_CONSTRAINTS.md` memory table (107 MiB real vs 239 MiB emulator in the same probe) | `core`, `platform` |
| 2 | **The render thread never reads files, decodes or swizzles.** Every asset kind, including actors, doors and interiors, goes through the streaming queue; there is no synchronous fallback and no flush in gameplay. Budget main-thread finishing per item, not per batch. | OPENSKY §6 | `asset`, `gfx` |
| 3 | **Lay out paks for large contiguous reads.** One file, entries ordered by cell neighbourhood, payloads GPU-ready. Aim for reads of hundreds of KiB; plan streaming around 5 MiB/s until measured. | BACKPORT storage table; D-050; OpenSKY archive rationale | `tools/oskc`, `asset` |
| 4 | **State-sorted submission with immutable material records.** No per-draw patching, index scanning, uniform block copies or sampler rebuilding; all programs created at load. | VITAGL per-draw list; BACKPORT 79.5% bookkeeping | `gfx` |
| 5 | **Separate opaque and alpha-test programs; no `discard` in opaque shaders.** Draw opaque first, then alpha test, then blend. LOD dither fades are a third variant used only while fading. | OPENSKY §1, §10; BACKPORT D-041 | `shaders`, `gfx` |
| 6 | **Watch the parameter buffer.** Count vertices/triangles submitted per frame, cap them through LOD, and size the buffer explicitly. OpenSKY needed 32 MiB near 200k triangles. | `main.c:1585` | `gfx`, `world` |
| 7 | **One fenced uniform/dynamic ring per in-flight frame**, released by the scene notification; no `sceGxmFinish` in the loop. Upload bone palettes once per actor, not once per batch. | VITAGL uniforms; OPENSKY §5 | `gfx` |
| 8 | **Do everything static offline:** swizzle, mips with alpha coverage, mesh bounds, terrain normals/lighting terms, collision structures, water geometry. | OPENSKY §3 | `tools/oskc`, `game` |
| 9 | **Test the transform and terrain conventions early** against real data: REFR `Rx(-rx)·Ry(-ry)·Rz(-rz)`, `VHGT` cumulative decode, swizzle bit order. A wrong convention looks plausible on unrotated objects. | OPENSKY data facts; VITAGL swizzle | `tools/oskc`, `tests` |
| 10 | **Gameplay is data driven and keyed by form id.** No per-quest C files, no location bounds in engine code, no index-keyed saves, and every fixed capacity logs and fails loudly. | OPENSKY §8, §9 | `game`, `core` |

## Smaller items worth doing

- Use SceKernel synchronisation objects for the job system, not newlib condition variables
  (BACKPORT gotchas) — `core`.
- Clamp frame delta after resume — `platform`/`game`.
- Buffer the log; flush on a timer and on error — `core`.
- Build the hitch logger and per-category cost toggle early (OPENSKY §1) — `core`, `bench`.
- Check shader register/instruction counts at build time and avoid the `psp2cgc` constructs listed in
  BACKPORT — `shaders`.
