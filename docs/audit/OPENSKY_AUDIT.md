# OpenSKY audit

Source: `~/OpenSK-Vita-refs/opensky`, single commit `480a040`. Paths below are relative to that tree.
It is a vitaGL (OpenGL-over-GXM) engine in C (`engine/src`, ~53k lines) with a Python converter
(`converter/`, ~17k lines).

**Licence:** no `LICENSE`/`COPYING` file at the repository root. Treat it as all rights reserved:
read it for ideas and facts about Skyrim data, copy no code.

**Evidence labels:** "source" = visible in code. "Reported" = a number the project states in docs or
comments; no raw hardware logs are in the repo, so these are unverified.

**Target mismatch:** `converter/nif.py` documents NIF 20.2.0.7 bsver 100 (`BSTriShape`), which is
Skyrim SE. We target LE (bsver 83, D-001), so its mesh decoding does not carry over.

## Reported performance (unverified)

| Number | Where |
|---|---|
| frames averaged ~37 ms (~27 fps), outdoor GPU/swap wait ~18 ms | `docs/STATUS.md:87` |
| Blue Palace 11 fps at 328k triangles; a governor caps ~160k then 140k | `docs/STATUS.md:190` |
| FSR 1.0 cost 70 ms/frame, removed | `engine/src/menu.c:232` |
| player movement + camera ray 7-9 ms/frame in one keep | `engine/src/collision.c:36` |
| `mallinfo`/`vglMemFree` heap walks are slow enough to throttle | `engine/src/perf.c:162-185` |
| "~365 MB usable" memory | `docs/OPENSKY_HANDOVER.md:103` |

## 1. Architecturally sound components

- **Streaming job interface** (`stream.h`, `stream.c`): `priority()` evaluated when a job is picked,
  `work()` on a worker, `finish(deadline)` on the render thread, `discard()` for stale results via
  generation counters. This shape is right. The weaknesses are in how it is used (§6).
- **Archived, indexed data** (`fileio.c`, `converter/pack_archives.py`): per-folder `.skpak` archives
  with a sorted name index, binary search, `sceIoPread` by offset. The packer's docstring gives the
  reason: the memory card scans directory entries linearly, and opening one of 11,000 loose meshes
  cost "much of a second" (reported).
- **Rooms and portals** for interiors (`objects.c:1440-1581`, `rooms_in_sight` at `:1487`).
- **Quarter-cell batches** for culling granularity.
- **Ring hysteresis** (`objects.c:940-964`, `FREE_MARGIN_M 15`): freeing by distance while requesting
  by square had re-requested diagonal cells every frame.
- **Opaque shader without `discard`** drawn first (`SOLID_FS`, `objects.c:1211`), because `discard`
  defeats SGX hidden surface removal.
- **Diagnostics:** hitch logger over 150 ms with heaviest sections (`perf.c:26,43`); in-game "Measure"
  mode that disables one category at a time and reports CPU and GPU cost (`main.c:366-424`);
  scripted `autotest.c` runs.

## 2. Computational inefficiencies

- **Terrain is lit on the Vita:** `build_cell_vertices` calls `lighting_bake` per vertex
  (`terrain.c:298`) and expands vertices to floats.
- **Collision is rebuilt on cell change:** `collision_job_work` (`objects.c:571`) transforms model
  collision triangles from a 7×7-cell source area (`COLLISION_SOURCE_RADIUS 3`, `:557,673-689`) into a
  world-space soup and buckets it again.
- **Budget list rebuilt every frame:** `choose_budget` (`objects.c:1747`).
- **Matrix read-back per use:** `shader.c:42-43` reads projection and modelview with `glGetFloatv`,
  then multiplies on the CPU.
- **Up to six passes over all cells** in `objects_draw` (`objects.c:1868`), `MAX_CELLS 128` (`:25`).
  `terrain_draw` (`terrain.c:538`) makes three passes over `MAX_SLOTS 400` (`:30`).
- **Texture cache is a linear name-string search** over `MAX_TEXTURES 1024` (`objects.c:26,143,176`).
- Batch bounds are recomputed from vertices at upload (`push_batch`, `objects.c:233`).

## 3. Work that belongs in the desktop converter

| Runtime work today | Evidence | Our home |
|---|---|---|
| terrain vertex lighting | `terrain.c:298` | `oskc` terrain |
| texture swizzle at load (`.sktex` stored linear) | `sktex.c:148-157` | `oskc` texture (D-002) |
| collision transform + spatial bucketing | `objects.c:571` | `oskc` cell (per-cell collision blob) |
| batch bounds | `objects.c:233` | `oskc` mesh/cell |
| water triangle CPU copies, flow tinting | `objects.c:214` (`keep_water`) | `oskc` world |

## 4. Memory-heavy structures

- 192 MiB newlib heap reserved up front (`main.c:97`).
- 32 MiB GXM parameter buffer (`main.c:1585`); the comment says ~200k triangles/frame in Whiterun were
  close to the 16 MiB default, causing partial renders.
- **Baked per-placement geometry** (no instancing): every placement duplicates vertices. Reported pack
  size ~6 GB for 28% of the map (`docs/STATUS.md`), ~11 GB in `BETA.md`.
- Terrain: 1221 vertices × 32 B ≈ 39 KiB per cell plus LOD copies.
- Actors keep CPU copies of source vertices, indices and skinned output per batch; loading all 505
  people's meshes eagerly took 148 MB (reported, `actors.c:768`).
- Model collision float soups are cached and never evicted.
- `objects_texture` pins textures permanently.

## 5. Render submission and state-change cost (counted from source)

| Path | Calls per unit | Notes |
|---|---|---|
| static batch (`draw_batch`, `objects.c:1411`) | 9 GL calls: 2× `glUniform4f`, 1× `glBindTexture`, 2× `glBindBuffer`, 3× `glVertexAttribPointer`, 1× `glDrawElements` | no texture/state sort; iteration is cell/group/LOD order |
| terrain cell (`terrain.c:538`) | 7: bind texture, bind VBO, 4× attribute pointer, draw | |
| skinned batch (`draw_skinned`, `objects.c:1956`) | ~14-16, including `glUniform4fv(bones, 192)` = 3 KiB **per batch**, not per actor (`:2005`) | up to 4 passes |
| dynamic items | client-memory arrays, copied by vitaGL every draw | |

A comment near the dissolve code notes that changing any uniform makes vitaGL re-upload the whole
uniform block, so `u_band` is set only on change (`objects.c:1845-1850`). See
[VITAGL_GXM_NOTES.md](VITAGL_GXM_NOTES.md) for what each GL call costs underneath.

## 6. Causes of streaming stalls

1. **Synchronous IO and upload on the render thread.**
   - Actors: `load_mesh` (`actors.c:511`) → `objects_texture` (`:473`) → `world_texture`
     (`objects.c:2233`), a blocking read and upload. Mitigated only by `MESHES_A_FRAME 1`
     (`actors.c:28`, "two at once were a stall").
   - Doors: `doors.c:88,114`. Interiors: `interior.c:141,168,329`, `objects_interior_tile`
     (`objects.c:1585`).
2. **`stream_flush()` blocks the render thread** at `main.c:1170,3887,4011,4510,4604`.
3. **One worker** does IO, mesh building, lighting and collision serially (`stream.c:94`).
4. **Deadline is coarse:** `STREAM_BUDGET_US 3000` (`main.c:103`, pumped at `:4814`) is only checked
   between batches; terrain `cell_job_finish` (`terrain.c:338`) is one unit.
5. **Uploads are expensive:** `glBufferData` copies from a malloc'd file image (double copy), and
   `sktex_upload` swizzles on the CPU and calls `sceGxmTransferFinish()` per mip (`sktex.c:157`).
6. **Memory reporting on every cell change:** `report_memory` calls `vglMemFree` three times
   (`objects.c:976-979`, called from `objects_update` at `:1057`).

## 7. Visual fidelity lost to substitutes

- Object textures default to 128 px; 256 only for actors, armour, clothes and signs
  (`converter/extract_objects.py` around `:155-170`).
- No normal maps; alpha/gloss dropped unless alpha tested.
- Terrain is a per-cell 256² composited colour map (~4.4 texels/m, layers reduced to 64 px) times one
  grayscale tundra detail texture.
- One fixed midday sun baked into vertex colour (`converter/bake_cells.py`, `bake_light`); time of day
  is only a tint.
- Per-vertex fog (which forced splitting long edges to 8 m).
- Procedural sky shader instead of the game's sky assets (`atmosphere.c`).
- Fire and glow as sprites; water as flat quads.
- Distant LOD from `MNAM` models or generated simplifications, not Skyrim's `.btr`/`.bto`.
- Decals lifted 1.5 cm; roads lifted/draped.

## 8. Gameplay hardcoded per quest or NPC

Measured with `wc -l` and `grep` over `engine/src` and `converter/`:

- Quest-specific C: `quests.c` 3385, `intro.c` 3811, `companions.c` 894, `college.c` 797,
  `thieves.c` 520, `brawl.c` 110: about **9.5k lines**, plus converter `quests.py` 1349,
  `companions.py` 359, `college.py` 263, `thieves.py` 246.
- A `QUEST_COUNT` enum (`quests.h:13-17`) with per-quest `switch` cases for objectives.
- 449 unique `T_<TYPE>_<formid>` text macros (704 uses) outside the gametext module.
- `intro.c` holds quoted ref/marker/trigger ids and literal coordinates and timing tables
  (e.g. `intro.c:1320,3161,3427`).
- Location special cases inside generic code: `HELGEN_*` bounds in `objects.c:48-53,585-595`; name
  substring tests in collision; `OPENING_MOVED`/`OPENING_REMOVED` lists in `extract_objects.py`.
- Hair is detected by texture-name substring (`actors.c:424`).
- Papyrus is not converted; `docs/STATUS.md` lists 31 of ~380 quests, each rebuilt by hand.

## 9. Decisions that constrain future work

- vitaGL as the renderer (fixes the per-draw cost model).
- Converted space in metres, Y-up (every Skyrim value must be converted on both sides).
- World geometry baked into world-space batches (no instancing, no moving/disabling single refs
  cheaply).
- World state switches as a 32-bit bitmask.
- Fixed caps that were silently exceeded (STATUS reports people 256, creature spawns 1400, kinds 256).
- Saves keyed by list index broke on re-export (fixed later by keying).
- Monolithic `main.c` with function-local statics leaked state across save/load
  (`AUDIT_HANDOFF_CLAUDE.md` §3).

## 10. Techniques worth reimplementing

| Technique | Reference | Our module |
|---|---|---|
| LOD cross-fade by 4×4 Bayer dither with complementary tests (only on fading draws, so opaque stays HSR-friendly) | `objects.c:1184-1210` | shaders, world |
| separate no-discard opaque program | `objects.c:1211` | shaders |
| watertight quantisation: snap positions to a power-of-two world grid before s16 packing | `converter/bake_cells.py` `quantize_watertight` | `oskc` |
| alpha-coverage-preserving mips, colour bleed, alpha-weighted resize | `converter/textures.py` `_preserve_coverage`, `_bleed`, `_resize` | `oskc` texture |
| rooms/portals culling | `objects.c:1440-1581` | world |
| load Skyrim's Havok collision (`bhk*`, compressed mesh, MOPP) instead of render triangles | `converter/nif.py` | `oskc`, game |
| 4 m CSR bucket collision grid | `collision.c` | game (built offline) |
| hitch log, per-category cost measurement, scripted runs | `perf.c`, `main.c:366-424`, `autotest.c` | core profiler, bench |
| dynamic resolution driven by swap wait, quality profiles | `main.c:255,437-460` | gfx |
| NEON skinning and distance-based pose rate | `skinvert.h`, `actors.c` | game, core |

## Skyrim data facts learned from the converter

Verify each against LE data before relying on it.

### REFR rotation
`converter/extract_objects.py:183` (`ref_transform`): `M = Rx(-rx) · Ry(-ry) · Rz(-rz) · scale`, with
standard counter-clockwise axis matrices and column vectors, so Z applies first, then Y, then X, all
clockwise. Translation is the REFR position. (Their engine-space conversion `C·M·Cᵀ` is unnecessary
for us: we stay Z-up.) The project reports that the opposite order left 22% of road surface more than
0.5 m off the ground around Whiterun against 6% for this order (unverified).

### LAND
`converter/terrain.py`:
- `VHGT`: f32 offset, then 33×33 signed bytes. Row start = offset + cumulative sum of the first
  column; each row is then a cumulative sum across. Multiply by 8 for game units. Cell = 4096 units.
- `VCLR`: 33×33×3. Row 0 is south.
- `BTXT` {u32 form, u8 quadrant}; `ATXT` {u32 form, u8 quadrant, u8 pad, u16 layer} followed by
  `VTXT` entries {u16 position, u16 unused, f32 opacity} on the 17×17 quadrant grid. Sort by layer.
  Quadrants are SW, SE, NW, NE.
- Texture chain `LTEX` → `TNAM` → `TXST` → `TX00`; default `textures\landscape\dirt02.dds`. Form ids
  need per-plugin remapping.
- Water height: `CELL.XCLW`, else the `WRLD.DNAM` default (f32 at offset 4) when `CELL.DATA` has flag
  0x2; |h| ≥ 1e6 means none.

### Other records
`XPRM` on collision markers holds half extents (type 1 = box, u32 at offset 28). `STAT.MNAM` begins
with the LOD model path. Placeable bases: STAT MSTT TREE FLOR FURN DOOR CONT ACTI LIGH.

### Texture conversion
DXT is kept as DXT (via `etcpak` when re-encoding), with the quality handling listed in §10. Runtime
swizzle is done on the Vita; their patched vitaGL forces CPU swizzle because the asynchronous
`sceGxmTransferCopy` path produced garbage in Vita3K and raced mip reallocation
(`patches/vitagl.patch`). The same patch preallocates full mip chains and grows the uniform ring from
2 MiB to 8 MiB.
