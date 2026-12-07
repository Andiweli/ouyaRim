# GXM behaviour notes (from vitaGL and the VitaSDK headers)

Source: `~/OpenSK-Vita-refs/vitaGL` HEAD `a226645` (LGPL-3.0, `COPYING.LESSER`) and
`~/vitasdk/arm-vita-eabi/include/psp2/gxm.h`. vitaGL is a **behaviour reference only**; we do not link
it and copy none of its code. Paths below are relative to `vitaGL/source` unless noted.

## Hard limits and defaults (`psp2/gxm.h`)

| Item | Value | Line |
|---|---|---|
| default parameter buffer | 16 MiB | 1223 |
| default VDM / vertex / fragment / fragment USSE ring | 128 KiB / 2 MiB / 512 KiB / 16 KiB | 1224-1227 |
| vertex attributes / streams | 16 / 16 | 1285-1286 |
| texture units / uniform buffers | 16 / 14 | 1287-1288 |
| tile size | 32×32 | 1290-1293 |
| alignment: colour surface / texture / depth-stencil / palette | 4 / 16 / 16 / 64 B | 1295-1298 |

Texture base formats (`:454-504`) include PVRT2/4, PVRTII2/4, ETC1 (needs the extended-format init
flag), UBC1-5, SBC4/5, 8- to 64-bit integer and F16 formats, SE5M9M9M9, F11F11F10, YUV, P4/P8.

## Memory (`utils/mem_utils.c`, `utils/gpu_utils.c`)

- One large memblock per pool, mapped to the GPU **once**, then sub-allocated:
  CDRAM `USER_CDRAM_RW` (256 KiB granularity), main `USER_RW` or `USER_RW_UNCACHE` (4 KiB),
  `USER_MAIN_PHYCONT_RW`/`NC_RW` (1 MiB), plus the Common Dialog budget (`mem_utils.c:423-517`).
- Comment at `mem_utils.c:442`: uncached memory has a smaller address mapping on Vita; vitaGL caps
  the uncached main pool at 200 MiB (`0xC800000`).
- Preference order for GPU data: CDRAM → main → PHYCONT → CDLG. For CPU-written data: main → PHYCONT
  → CDLG → CDRAM (`gpu_utils.c`, `gpu_alloc_mapped_aligned_for_{cpu,gpu}_inner`). Our inference:
  CDRAM comes last for CPU-written data because CPU access to it is slow.
- Pool block headers live in ordinary cached heap memory because the pools are uncached.
- USSE code memory is mapped separately (`sceGxmMap{Vertex,Fragment}UsseMemory`).
- **Deferred free:** GPU-referenced memory is released only after enough frames have passed
  (`FRAME_PURGE_FREQ 4`, `shared.h:49`).

## Textures

### Compressed sizes (`utils/gpu_utils.c:507-531`, `gpu_get_compressed_mip_size`)
| Format | Bytes for a w×h level |
|---|---|
| UBC1, UBC4, ETC1, PVRTII4 | `((w+3)/4) * ((h+3)/4) * 8` |
| UBC2, UBC3, UBC5 | `((w+3)/4) * ((h+3)/4) * 16` |
| PVRT 2bpp | `(max(w,16) * max(h,8) * 2 + 7) / 8` |
| PVRT 4bpp | `(max(w,8) * max(h,8) * 4 + 7) / 8` |
| PVRTII 2bpp | `ceil(w/8) * ceil(h/4) * 8` |

The mip chain is the sum of the levels, halving each dimension with a floor of 1, tightly packed with
no padding between levels (`:533-549`). vitaGL computes the chain from the next power of two.
Uncompressed levels use a stride of `max(w, 8)` pixels.

### Swizzled layout
`utils/texture_swizzler.cpp:17-33` (Morton helpers) and `:269-362` (`SwizzleTexData*`):
- the unit is one texel, or one 4×4 block for compressed formats;
- within a square of side `min(width_units, height_units)` the destination index interleaves bits
  with **Y in the even bits (bit 0) and X in the odd bits**: `index = Part1By1(y) | Part1By1(x) << 1`;
- for non-square textures the bits above that square advance linearly along the longer side
  (the twiddle masks include every bit above `tileSize²`).

So for blocks `(1,0)` is at index 2 and `(0,1)` at index 1. Our `oskc` swizzler needs a unit test for
exactly this, plus a rectangular case, plus a Vita3K visual check.

vitaGL also uses `sceGxmTransferCopy` (linear → swizzled, RAW64/RAW128) for power-of-two sizes up to
2048; OpenSKY had to disable that path (async, races mip reallocation, garbage in Vita3K). Swizzling
offline avoids both.

### Texture control words (`utils/gxm_utils.h:155-161`)
Width-1 and height-1 are 12-bit fields (**max 4096**), mip count 4 bits, data address 4-byte aligned.

## Initialisation (`gxm.c:405-480`)

- `SCE_GXM_INITIALIZE_FLAG_EXTENDED_FORMAT`; `displayQueueMaxPendingCount = buffers - 1`, 3 buffers by
  default (`gxm.c:48`); then `sceGxmVshInitialize`.
- Context ring buffers are 4 KiB aligned and use the SDK default sizes.
- System-app quirk: forced to 2 buffers, and a FIXME notes that disabling MSAA stops the shader
  patcher compiling fragment programs in that mode.

## Display and synchronisation

- Display callback: `sceDisplaySetFrameBuf(NEXTFRAME)` then
  `sceDisplayWaitVblankStartMulti(interval)` (`gxm.c:255-286`). A8B8G8R8, linear colour surfaces,
  allocations rounded to 1 MiB.
- One `SceGxmSyncObject` per display buffer (`gxm.c:517`).
- On-screen scenes pass the back buffer's sync object to `sceGxmBeginScene` (`gxm.c:668`); offscreen
  scenes pass NULL (`:732`).
- `sceGxmEndScene(ctx, NULL, &notification)` increments a fragment notification used as a GPU fence
  (`gxm.c:610-615`).
- Flip: `sceGxmDisplayQueueAddEntry(front_sync, back_sync, data)` (`gxm.c:1005`);
  `sceGxmPadHeartbeat` each frame (`:907`).
- `sceGxmFinish` appears only in teardown and resize paths.
- `sceGxmEndScene` resets the viewport (comment `gxm.c:743`). Finish the scene before changing a
  render target's descriptors (`framebuffers.c:44`).
- Render targets declare `scenesPerFrame` (up to `MAX_SCENES_PER_FRAME 8`, `gxm.c:26`); large targets
  use 1.
- Depth is force-loaded/stored only when a later pass needs it. Do this: on a tile-based GPU every
  unnecessary load/store is bandwidth.
- Depth surface stride is expressed in multiples of 32 samples.

## Uniforms

vitaGL reserves uniform memory from a CPU-mapped circular pool (`utils/gxm_utils.c:224-245`). It wraps
**without any GPU fence** and only logs when it wraps twice in one frame; OpenSKY had to enlarge the
pool from 2 MiB to 8 MiB. Our renderer should own one ring per in-flight frame, guarded by the frame
notification, and assert on overflow.

## Vertex programs

The shader patcher builds vertex programs per attribute layout, so vitaGL keeps a small
set-associative cache of them (`utils/gxm_utils.c:139-220`). We have a fixed set of vertex formats
(D-003): create every program at startup and never patch during a frame.

## Per-draw CPU work that a native renderer avoids

From `_glDrawElements_CustomShadersIMPL` and helpers (`custom_shaders.c`):

1. rebuild/patch the fragment program for current blend state;
2. per texture unit: apply sampler overrides (about seven texture state setters), then bind;
3. vertex program cache lookup by attribute layout;
4. **scan the whole index buffer for the maximum index** when attributes are not all in buffer objects;
5. attribute alignment fix-ups (`custom_shaders.c:2800-2811`) and copies of client arrays into
   temporary mapped memory;
6. copy the whole uniform block for any change;
7. `sceGxmSetVertexStream` per attribute.

Native design: immutable material records holding program pointers and a ready-made
`SceGxmTexture`; one interleaved stream per mesh; sort keys that group program → texture → mesh; set
state only when it differs from the last draw; reserve uniforms from the frame ring.
