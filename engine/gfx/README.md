# engine/gfx — native SceGxm renderer (owner: Agent A)

Vita-only, main-thread-only. Public API: `gfx/gfx.h` (+ `common/gpu_api.h` via `osk_gfx_gpu_api()`).
Portable, host-tested parts: `gfx_alloc.[ch]` (allocators), `gfx_texlayout.h` (GXM swizzle/mip rule).
Bench hooks (not engine API): `gfx_bench.h`.

## Files
| File | Role |
|---|---|
| `gfx.h` | public API: init/shutdown, frame, submit, debug text, stats, diagnostics |
| `gfx_alloc.[ch]` | `GfxRange` best-fit offset allocator with external metadata, `GfxDefer` fence queue, `GfxHandles` |
| `gfx_texlayout.h` | swizzle index, level sizes/offsets, mip cap, CPU swizzler (reference for the converter) |
| `vita/gfx_gxm.c` | GXM init, memory pools, context, display queue, frame fences, deferred frees, frame ring |
| `vita/gfx_program.c` | embedded GXP registry, (vertex layout × blend) program cache, cached uniform/sampler locations |
| `vita/gfx_resource.c` | `OskGpuApi`: in-place OSKM / OSKT / OSKL, material → program mapping, default texture |
| `vita/gfx_submit.c` | radix sort by `sort_key`, redundant state filtering, per-draw uniforms |
| `vita/gfx_text.c` | 5×7 bitmap font atlas + batched overlay (one draw per frame) |
| `vita/gfx_bench.c` | bench hooks (raw meshes, off-screen scenes, framebuffer dump) |

## Memory placement (decision)
| Data | Where | Why |
|---|---|---|
| Display buffers (3 × 960×544 RGBA8) | CDRAM | scanned out + written every frame by the GPU; CDRAM is the GPU's fast local memory |
| Static mesh payloads (OSKM: header, tables, vertices, indices) | CDRAM pool, overflow → main pool | read by the vertex fetch every frame; written once by the IO thread's `sceIoRead` |
| Texture payloads (OSKT) | CDRAM pool, overflow → main pool | the biggest GPU read bandwidth consumer; written once |
| Terrain payloads (OSKL), shared terrain index buffer, font atlas, default texture | CDRAM | same as meshes |
| VDM / vertex / fragment rings (default uniform buffers live here) | uncached main | CPU-written every draw, GPU-read once; keeps CDRAM for assets |
| Frame ring (debug text vertices, future dynamic geometry), 3 segments | uncached main | CPU-written, consumed once |
| Depth/stencil (S8D24, tiled) | uncached main | **no force load/store**: lives on-chip, cleared for free via background depth; memory is only touched on parameter-buffer partial renders, so it does not deserve CDRAM |
| Shader patcher buffer, USSE code (vertex/fragment) | uncached main (USSE-mapped) | small, required mappings |
| Mesh/submesh/material tables used by `osk_gfx_submit` | **cached CPU memory** (copied at `mesh_create`) | the CPU must never read GPU memory in the frame loop (CDRAM / uncached reads are slow) |

Pools are single `sceKernelAllocMemBlock` blocks (`USER_CDRAM_RW`, 256 KB granularity; `USER_RW_UNCACHE`, 4 KB)
mapped once with `sceGxmMapMemory` and sub-allocated by `GfxRange` (best fit, 128-byte payload alignment,
metadata outside GPU memory). Sizes come from `OskGfxConfig` (defaults 64 MB CDRAM, 32 MB main) until the
T-C2 memory probe gives real limits. `osk_gfx_stats()->gpu_mem_used_kb/total_kb` reports usage.

## Frame / fence model
- 3 display buffers, `displayQueueMaxPendingCount = 2`, display callback flips with `SETBUF_NEXTFRAME` and
  waits `vblank_interval` vblanks (0 = uncapped for benchmarks).
- Frame `f` ends its display scene with a fragment notification writing `f` into notification slot
  `f % 8`. Scenes complete in order, so `completed` advances by polling the slots; no thread needed.
- `begin_frame()` waits (only if needed) for frame `f-3` — the last user of this frame's ring segment —
  then retires deferred frees. No `sceGxmFinish` anywhere except `osk_gfx_shutdown()`.
- `*_destroy()` frees CPU-side records immediately and queues the GPU block tagged with the frame being
  built; it is released once `completed >= tag` (GPU finished every frame that could reference it).
  Verified in Vita3K: 1 pending after destroy at frame 61, 0 pending 4 frames later.

## Programs and the shader ABI the renderer feeds
Programs are created from embedded GXPs (`shaders/embed_shaders.h`, `osk_shader_blob(name)`), one
patcher registration per blob, one program per (vertex shader, fragment shader, vertex layout, blend).
Vertex attributes are bound by name per `OskVertexFormat`: `aPos` (S16×3, unnormalised), `aNormal`
(S8N×3), `aUV` (F16×2), `aColor` (U8N×4), `aTangent` (S8N×4), `aWeights` (U8N×4); terrain has no `aUV`.
Default-uniform names written per draw when present (f32 → direct store at the cached word offset;
other precisions → `sceGxmSetUniformDataF`):
- vertex: `uMVP` (float4x4), `uWorld` (3×4 or 4×4 rows), `uPosScale`/`uPosBias` (float3/4),
  `uSunDirObj` (sun direction in object space), `uSunDir`, `uSunColor`, `uAmbient`, `uFogParams`
  (fog = saturate(clip.w·x + y)), `uCamPos`, `uUVXform` (terrain), `uScreen` (overlay).
- fragment (re-reserved only when the program or alpha ref changes): `uFogColor`, `uAlphaRef` (0..1).
- samplers: `uDiffuse`, `uNormal`/`uNormalMap`, `uGlow`, `uFont`.
- **Dequantisation rule:** if the vertex program has no `uPosScale` parameter, `pos_scale/pos_bias` are
  folded into `uMVP` on the CPU (cheapest VS); if it has one, `uMVP = VP·World` and the shader dequantises.
- Material class → shader names (Agent E's files, falling back to `bringup_*` when not embedded):
  `lit_v/lit_f/lit_at_f`, `lit_nm_*`, `foliage_v/foliage_f`, `effect_*`, `water_*`, `sky_*`,
  `lod_v/lod_f/lod_at_f` (see `k_class` in `vita/gfx_resource.c`).

## Clip-space / winding convention
GL-style clip space (NDC z ∈ [-1, 1], y up); viewport maps z to [0, 1] and flips y. Front faces are CCW in
NDC (`OSK_GFX_F_FRONT_CW` flips this). Verified in Vita3K: single-sided terrain (CCW from +Z) is visible
from above with back-face culling on.

## GXM swizzled texture layout (verified in Vita3K, cross-checked with an open-source GXM wrapper)
See the comment block at the top of `gfx_texlayout.h`; summary:
1. Elements: texels for uncompressed formats; 4×4 blocks for UBC1–5 (8 B UBC1/UBC4, 16 B UBC2/3/5).
2. In an element grid `ew×eh` (powers of two), `m = min(ew, eh)`, `k = log2(m)`:
   `index(x, y) = morton(x mod m, y mod m) + ((x >> k) + (y >> k)) · m²`, morton with **y in bit 0, x in bit 1**.
   A non-square level is a row (w > h) or column (h > w) of m×m Morton squares.
3. Levels are packed back to back, no padding; level i is `max(1,w>>i) × max(1,h>>i)`, size
   `ceil(lw/4)·ceil(lh/4)·blockbytes` (UBC: 4×4, 2×2 and 1×1 levels are one block each).
4. Mip count ≤ `floor(log2(min(w, h))) + 1`.
5. A mip tail (levels k..n) is byte-identical to a full chain of a `(w>>k)×(h>>k)` texture, so it can be bound
   directly with base = level k, provided the level-k offset is 16-byte aligned (`SCE_GXM_TEXTURE_ALIGNMENT`).
   Verified in Vita3K for both a full payload (base = mip 2) and a tail-only buffer (base = mip 1).
6. Cross-check with the converter: 5 Whiterun/farmhouse meshes (STATIC_NM, 44 submeshes) and their 26 swizzled
   UBC1/UBC3 textures from Agent B1's `textures.osk` render correctly in Vita3K through `OskGpuApi`
   (bench quick mode, `window_real.png`).

## Integration (engine/app)
```c
OskGfxConfig cfg = {0};          /* defaults: 64 MB CDRAM, 32 MB main, 256 KB ring */
cfg.vblank_interval = 2;         /* 30 Hz lock (1 = 60 Hz) */
osk_gfx_init(&cfg);
const OskGpuApi *gpu = osk_gfx_gpu_api();   /* hand to engine/asset (osk_res_*) */
for (;;) {
    /* game + world: build OskFrameView view and OskDrawList list (frame allocator) */
    osk_gfx_begin_frame();
    osk_gfx_submit(&view, &list);
    const OskRenderStats *s = osk_gfx_stats();  /* previous frame */
    osk_gfx_debug_text(8, 8, 0xFFFFFFFF, "draws %u tris %u cpu %.2f ms", s->draw_calls, s->triangles, s->cpu_submit_ms);
    osk_gfx_end_frame();
}
```
Link `osk_gfx` **and** `osk_shaders`, plus `SceGxm_stub SceDisplay_stub SceSysmem_stub SceProcessmgr_stub
SceLibKernel_stub` (the osk_gfx module currently declares `SceSharedFb_stub`, which VitaSDK lacks).
Terrain draw items: one item per quadrant (`submesh` = 0..3).

## Known limitations / next steps
- `gpu_frame_ms` is only measured with `OSK_GFX_F_GPU_SYNC_TIMING` (time from `sceGxmEndScene` to fragment
  completion, serialising CPU/GPU); otherwise -1.
- No off-screen pass API yet (shadow maps, reflections): the bench uses `gfx_bench_offscreen_scenes()`.
- Terrain renders the base layer only (splat weights not bound yet).
- Fragment default-uniform persistence across draws (reserve only on change) matches the open-source
  wrapper's behaviour and Vita3K; confirm on hardware.
- Real-hardware numbers: none yet. Vita3K numbers are EMULATOR (correctness only).
