# B6 converter notes: contract v1.4 landscape data (2026-12-08)

Tree LOD, enable parents, water and grass. Facts below were measured on the user's Skyrim LE install (Skyrim.esm +
Update.esm, `Skyrim - Meshes.bsa` / `Skyrim - Textures.bsa`). No Bethesda bytes are in the repo. The tests in
`tests/oskc_landscape_test.cpp` use synthetic records and files only. Record layouts come from xEdit's
`Core/wbDefinitionsTES5.pas` (tag dev-4.1.6, MPL 2.0) and were checked for plausibility against the real values below.

## Contract v1.4 summary

| where | what |
|---|---|
| `osk/world.h` `OskWorldLodEntry.kind` 2 | tree LOD block. `mesh_key` = key of an **OSKB** payload (not a mesh). Runtimes that draw only kinds 0 and 1 must ignore kind 2. `engine/world` already filters by kind. |
| `osk/world.h` `OSK_REFF_ENABLE_PARENT` (bit 9) | the ref has an XESP enable parent |
| `osk/world.h` `OskCellEnableParent` (16 B) | `ref_index`, `parent_form_id`, `flags` (`OSK_ENABLE_PARENT_OPPOSITE` 1, `OSK_ENABLE_PARENT_POP_IN` 2), `parent_ref_index` (0xFFFFFFFF = the parent is not in this cell) |
| `osk/world.h` `OskCellHeader` | `reserved[0..2]` renamed to `enable_parent_count`, `enable_parent_offset`, `water_form_id`, and `reserved[3]` became `reserved`. The size (160) is asserted. Older paks have zeros there. |
| `osk/landscape.h` (new) | OSKB tree billboards, OSKQ water table, OSKG grass description. All three use pak type `OSK_ASSET_WORLD` and live in the world pak. Key helpers: `osk_treelod_key`, `osk_water_table_key`, `osk_grass_table_key`. |

No existing struct changed layout. Static asserts cover `OskCellHeader` (160), `OskWorldHeader` (92),
`OskWorldLodEntry` (16) and every new struct. The headers compile with the host compiler and with `arm-vita-eabi-gcc`.

## Tree LOD (.btt / .lst)
- The archives hold `meshes/terrain/tamriel/trees/tamriel.4.X.Y.btt`: 329 blocks, all level 4 (4x4 cells). There is
  one `tamriel.lst` (1092 B, 34 billboards) and one atlas `textures/terrain/tamriel/trees/tamrieltreelod.dds`
  (1024² DXT3, 11 mips). The LE archives have no `tamrieltreelod_n.dds`. osk-mesh still lists it as missing; that
  is harmless.
- **.lst layout:** `u32 count`, then `count` x 32 B records: `u32 index, f32 width, f32 height, f32 u_min, v_min,
  u_max, v_max, u32 0`. Width and height are world units: pines measure 566 x 1521 to 863 x 2556. The uv rectangles sit
  in 4 rows of the atlas, and a few exceed [0,1] by less than 0.001.
- **.btt layout:** `u32 type_count`, then per type `u32 lst_index, u32 count` followed by `count` x 32 B instances:
  `f32 x, y, z, f32 a, f32 scale, u32 ref_form_id, u32 type_ordinal, u32 garbage`. The parser requires that the whole
  file is consumed, and all 131 converted Tamriel blocks pass.
  - x, y and z are world space. Over the 705 instances whose TREE REFR is in the converted region, they equal the
    REFR position (max error 0.001 units). `scale` equals the REFR XSCL (max error 0.0075 after u8 quantisation).
    `ref_form_id` is the TREE REFR form id.
  - `a` is a float in [0, 2pi). It is **not** the REFR z rotation: the difference is uniformly distributed over the
    705 matched refs. Its meaning is unknown, so OSKB keeps it only as `rot`, for crossed-quad variation.
  - The 7th u32 counts the type groups (0, 1, 2, ...). The 8th looks like uninitialised memory and is ignored.
- **Placement and texcoords (checked visually in osk-view):** the billboard's bottom edge is at pos.z, and
  uv_min.y is the top of the tree. In `captures/b6/hills_south_treelod.png` the billboards stand on the terrain,
  upright. OSKB sorts instances by cell, so the runtime can hide a whole cell once it shows full-detail refs.
- **Output (default region, 16-cell margin):** Tamriel has 131 OSKB blocks, 18,164 instances, 1,495 cell ranges and
  428 KB. WhiterunWorld has 88 blocks, 12,347 instances and 291 KB, using Tamriel's LOD through PNAM 0x02 and keyed
  with the LOD world (Tamriel). Conversion adds well under 0.1 s to osk-world (total 1.3 s).
- **Atlas:** class LOD would cap it at 256, so it gets its own cap, `TexOptions::tree_lod_atlas_cap = 512`
  (1024 DXT3 becomes 512 UBC2, 350 KB, 10 mips).

## Enable parents (XESP)
- XESP is 8 B: `u32 parent ref`, `u8 flags` (bit 0 = set enable state to opposite of parent, bit 1 = pop in), and 3
  unused bytes. The converter stores it for every ref in exteriors and interiors.
- Counts in the default sets: Tamriel 295 refs (24 opposite, 191 with the parent in the same cell), WhiterunWorld 350,
  interiors 455.
- The runtime rule: the child is enabled iff `parent_enabled XOR opposite`. The parent can be in another cell or be an
  actor, so resolve it by form id. Persistent parents are distributed by position like other refs. The
  `OSK_REFF_DISABLED` initial state still applies to the parent.

## Water (WATR / XCWT / XCLW / WRLD NAM2-4)
- **WATR DNAM** is 228 B in LE. The SSE layout adds a flowmap scale (232 B). Offsets used: 16 sun specular power, 20
  reflectivity, 24 fresnel, 32/36 fog above near/far, 40/44/48 shallow/deep/reflection colour (rgba8), 52 texture
  blend (u8), 96 noise falloff, 100-108 wind direction x3 (the values 0..360 look like degrees), 112-120 wind speed x3,
  132 fog above amount, 140/144/148 fog under amount/near/far, 152 refraction magnitude, 156 specular power, 164
  specular radius, 168 specular brightness, 172-180 noise UV scale x3, 184-192 amplitude x3, 196 reflection magnitude,
  200 sun sparkle magnitude, 204 sun specular magnitude, 208-220 depth reflections/refraction/normals/specular, 224 sun
  sparkle power. ANAM is the opacity (u8). FNAM bit 0 is "causes damage". NAM0/NAM1 are the linear/angular velocity.
  NAM2..NAM4 are the noise texture paths.
- **Real values:** `DefaultWater` 0x18 has opacity 30, shallow 37,52,37, deep 5,16,5, reflection 103,122,117, fog
  above 0..110 (x0.93), fresnel 0.05, noise UV 1920/6703/488. `DefaultCreekWater` 0x15427 has opacity 0 and fog 10..90.
  `RiverWaterFlowNE` 0xE717C has opacity 50 and fog -10..150. All three use `textures/water/defaultwater.dds` (512²
  DXT1) for every noise layer. That texture is converted and listed in `textures_needed.txt`.
- **World:** Tamriel NAM2 = NAM3 = 0x18. NAM4 (the LOD water height) is -14000, the same as the DNAM default water
  height. Tamriel's distant water therefore comes from the .btr water shapes at their own heights, not from a
  world plane. NAM3/NAM4 are not in xEdit's TES5 WRLD definition (UESP lists them), so they are read only when
  present. The use-parent water flag (PNAM 0x08) takes the parent's NAM2/NAM3/NAM4.
- **Cells:** all 168 region cells have DATA flag 0x2 ("has water"). 34 have a water height above -14000 (rivers and
  lakes), and 32 override the water type with XCWT. `OskCellHeader.water_form_id` = XCWT, otherwise WRLD NAM2. For
  interiors it is XCWT only, and 0 means the engine default. xEdit notes that interior XCLW is unused by Skyrim.
- **OSKQ payloads:** Tamriel 832 B (3 types), WhiterunWorld 320 B (1), interiors 320 B (1).
- **osk-view mapping (approximation):** depth fog through the water column behind the surface,
  `sat((thickness - fog_above_near) / (far - near)) * fog_above_amount`, lerps the shallow colour to the deep colour.
  Fresnel `r0 = fresnel` with Schlick reflects the reflection colour weighted by `reflectivity`. Sun specular uses
  `sun_specular_power` / `sun_specular_magnitude`. Alpha is `max(opacity/100, fog)` plus the fresnel term. The
  thickness comes from the scene depth behind the surface. Compare `captures/b6/river_watr.png` with
  `river_before.png`. This is not verified against the game.

## Grass (GRAS / LTEX GNAM)
- **GRAS DATA** is 32 B: `u8 density, u8 min slope, u8 max slope, u8 -, u16 units from water, u16 -, u32 water mode
  (0..7), f32 position range, f32 height range, f32 colour range, f32 wave period, u8 flags (1 vertex lighting, 2
  uniform scale, 4 fit to slope), 3 -`. LTEX lists its grasses as one `GNAM` (GRAS form id) per entry.
- **Region:** 16 GRAS types and 11 LTEX grass sets. 141 of 168 cells have grass in at least one stored layer slot.
  The densities run 3..37: FieldGrass01 32, FernGrass01 37, TundraGrass04 19. Every type has flags 0x6. Three water
  grasses (kelp, rock grass) have units-from-water 105..390 with mode 2 (below, at least).
- **Lost layers:** in 124 quadrants a terrain layer dropped by the 4-layer limit carried grass. Those grasses are not
  in the description. Grass LTEXs are often weak layers rather than the base: Riverwood (4,-12) has grass only in
  layer slot 4 of two quadrants.
- **Meshes** (already converted through the `meshes/landscape` prefix, and now also in `meshes_needed.txt`): 26 grass
  NIFs of 3..54 triangles. Examples: `fieldgrass01` 3, `tundragrassobj04` 32, `rockgrass01` 54.
- **Cost, measured.** The estimate is computed by osk-world from GRAS density x mean terrain layer weight, assuming
  density = percent per 20-unit candidate point. It is not a game measurement. Expected instances per grass cell at
  Skyrim spacing 20: mean 2,401, median 1,751, max 9,387. With the recommended Vita parameters (spacing 64, radius 2048,
  per-point probability kept = budget mode) that gives a mean of 184 and a max of 720 instances in view range.
  osk-view expansion counts (CPU reference, not Vita timings) at the meadow viewpoint (3,-6):
  - budget mode: 3,217 candidate points, 536 instances, 13.8k triangles;
  - density-matched mode (k = (64/20)², radius 1500): 1,137 instances, 32.7k triangles
    (`captures/b6/meadow_grass_{budget,matched}.png`).

  The OSKG table itself is 8.3 KB for Tamriel. Nothing per blade is stored.
- **Recommendation for Vita:** use budget mode (spacing 64, radius 2048) or density-matched mode at radius ≤ 1500.
  Expand per cell as the camera moves (deterministic seeds). Batch by grass type (one mesh, one material) with a
  per-instance matrix stream or a pre-built instance buffer per cell-quadrant, alpha-test, and fade with distance.

## Build / tools
- `osk-world` gained `--no-tree-lod --no-grass --no-water --tree-lod-margin N --grass-spacing U --grass-radius U`. It
  reads the BSAs for `.btt/.lst`. The report has new sections for tree LOD, enable parents, water and grass (with
  the cost estimate).
- `scripts/build_data.sh` is unchanged: the world passes list the atlas, the water textures and the grass meshes, and
  stage 5 converts them. It is still one command with an atomic publish (temp file + rename).
- `osk-view` draws tree LOD billboards and uses WATR water parameters by default (`--no-tree-lod`, `--no-watr` turn
  them off). `--grass [--grass-spacing U --grass-radius U --grass-match-density]` runs the reference OSKG expansion.

## Requests for runtime agents (engine/* is not B6's to edit)
1. **World (D):** read OskWorldLodEntry kind 2 (OSKB from the world pak). Build one static vertex buffer per block:
   4 vertices per tree with a corner index, expanded to a camera-facing quad in the vertex shader (cylindrical, about
   Z), or 2 crossed quads using `rot`. Draw it alpha-tested with the atlas (`atlas_key`). Skip the OskTreeLodCell
   ranges of cells that show full-detail refs, using the same rule as `lod_block_covered` for objects. Select blocks
   like the other L4 LOD blocks. In the default region this is ~18k quads.
2. **World/game:** respect `OSK_REFF_ENABLE_PARENT`: child enabled = parent enabled XOR `OSK_ENABLE_PARENT_OPPOSITE`.
   Resolve `parent_form_id` across loaded cells, persistent refs and actors. Re-evaluate it when scripts
   enable or disable a parent (Q1 quest natives).
3. **gfx (E3):** feed the water program from OSKQ through the cell's `water_form_id` (or `lod_water_form_id` for .btr
   water shapes): shallow/deep/reflection colours, `fresnel`, `reflectivity`, `fog_above_*` (depth fog needs scene
   depth, otherwise use a constant view-angle term), `sun_specular_*`, and `noise_texture_key[0..2]` scrolled by
   `noise_wind_dir/speed` at `noise_uv_scale`.
4. **Grass (new module):** expand OSKG per cell-quadrant near the camera (budget mode: spacing 64, radius 2048, about 200
   to 700 instances and ≤ 15–20k triangles in view at the measured densities). Batch by type, alpha-test, distance fade, and
   use deterministic seeds. Apply the water rule for the 3 water grasses using the cell water height.
