# World converter (B2): verified format facts and conventions

Facts below were checked against the user's Skyrim LE install (Skyrim.esm + Update.esm). No Bethesda bytes
are stored in the repo; the tests in `tests/oskc_world_test.cpp` build synthetic records.

## ESM structure (TES4 format, Skyrim)
- Record header 24 B: type, data_size, flags, form_id, vc info, version (u16), unknown (u16). Group header 24 B:
  "GRUP", group_size (incl. header), label, group_type, stamp, unknown.
- Compressed records (flag 0x00040000): u32 decompressed size + zlib stream. The converter inflates only the
  records it reads (CELL/REFR/LAND/base forms); the full index of 870,856 records (50,713 groups) is built from
  headers in about 0.25–0.4 s.
- `XXXX` subrecord (size 4) gives the real size of the next subrecord.
- Group types: 1 world children (label = WRLD id), 4/5 exterior block/sub-block (label = s16 y | s16 x << 16),
  6 cell children (label = CELL id), 8 persistent, 9 temporary.
- FormID remap: the top byte of a file-local id indexes that file's MAST list. An index >= the master count means
  the file's own load index. The last plugin in load order wins.
- **Tamriel's persistent cell (0x00000D74) carries XCLC (0,0) and record flag 0x400.** It must not be treated as the
  exterior cell (0,0). Persistent references (14,644 in Tamriel) live in its persistent group. The converter
  assigns each one to the exterior cell that contains its position.
- Localized plugins (TES4 flag 0x80): FULL and similar subrecords hold a u32 string id. That id is looked up in
  `Strings/<Plugin>_<Lang>.STRINGS` (NUL-terminated strings) or `.DLSTRINGS`/`.ILSTRINGS` (u32 length prefix).

## References
- DATA = pos[3], rot[3] (radians). XSCL = uniform scale. Record flags used: 0x400 persistent, 0x800 initially
  disabled, 0x8000 visible when distant. XESP (enable parent) is stored since contract v1.4 (B6): flag
  OSK_REFF_ENABLE_PARENT + the cell's OskCellEnableParent table (B6_FORMAT_NOTES.md).
- **Euler convention:** `R = Rx(-rx) · Ry(-ry) · Rz(-rz)`, with column vectors and the standard counter-clockwise
  `Rk`. The object rotates about Z first, then Y, then X, each clockwise. The world matrix is `[s·R | pos]`,
  row-major 3x4. The closed form is in `world_math.h`.
  - Sources: Gamebryo's `NiMatrix3::FromEulerAnglesXYZ` (clockwise X·Y·Z); OpenMW `components/misc/convert.hpp`
    `makeOsgQuat` = `Quat(rz,-Z)*Quat(ry,-Y)*Quat(rx,-X)` (OSG applies the left factor first); OpenSKY's
    `ref_transform`.
  - Data check (the converter report's "euler check"): for 390 tilted road pieces in the region, the mesh up axis
    was compared with the terrain normal. With XYZ the mean error is 4.09° and 69.7% are within 5°. With the ZYX
    alternative the mean error is 9.72° and 29.5% are within 5°. XYZ is closer in 309 of 390 cases.
  - Sanity: `rz = +90°` turns the object's +Y (north) to face +X (east): compass heading, clockwise from above.

## Base objects
- Rendered refs: STAT, MSTT, TREE, FLOR, FURN, DOOR, CONT, ACTI, TACT, LIGH, ADDN, MISC, WEAP, ARMO (MOD2 world
  model), BOOK, ALCH, INGR, KEYM, SLGM, AMMO, SCRL, APPA, NOTE. The model is MODL, normalised to `meshes/...`.
- Markers (OSK_REFF_MARKER, never rendered): IDLM, SOUN, ASPC, STAT with record flag 0x00800000, models named
  `marker*`/`xmarker*` or under `markers/`/`editor/`, model file names containing "marker" outside `clutter/`
  (furniture animation markers such as `furniture/wallleanmarker.nif`, `critters/crittermarkersmall.nif`;
  `clutter/civilwar/cwmapmarkers02.nif` is visible and stays rendered), and refs with XMRK (map markers).
- Not converted: TXST refs (decals, 13 in the region), plus ACHR/PGRE/PHZD (actors, grenades, hazards) and NAVM.
- LIGH: DATA radius (u32 @4), colour rgba (@8), flags (@12); FNAM = fade. REFR XRDS overrides the radius.
  OskCellLight.color[3] holds the low 8 bits of the light flags.

## Terrain (LAND)
- VHGT: `z = 8·(offset + Σ deltas)`. The first column accumulates down the rows and each row accumulates across.
  Row 0 is south. Checked against map-marker heights (Riverwood marker z = -140 inside the cell's terrain range
  -448..-8).
- VNML is signed s8 xyz. Checked: stored normals agree with normals from the decoded heights, with a mean of
  1.76° over 151,200 vertices.
- Quadrants: 0 SW, 1 SE, 2 NW, 3 NE. VTXT position = y·17 + x within the quadrant.
- BTXT/ATXT go through LTEX.TNAM to TXST.TX00 (diffuse) and TX01 (normal). A missing BTXT uses
  `textures/landscape/dirt02.dds` (assumed engine default; used once in the region).
- Layer blending (assumption): layers stack in ascending ATXT layer order over the base, each with its own
  opacity. The effective weight is `e_i = a_i·Π_{j>i}(1-a_j)` and the base weight is `Π(1-a_j)`. The 4 strongest
  layers (summed over the quadrant) are kept and renormalised per vertex. In the region, 325 of 672 quadrants
  drop 1 layer and 12 drop 2.
- Quantisation: x/y at 0.25 units relative to the cell origin (q = column·512). z uses a power-of-two step of at
  least 0.25 and a bias snapped to a multiple of 8, so shared edges between cells dequantise identically.
- Index buffer: 16·16·2 = 512 triangles = **1536 indices** (world.h's comment "768 tris / 1536*3 u16" is
  inconsistent). Triangles are counter-clockwise seen from +Z: (x,y) (x+1,y) (x+1,y+1) and (x,y) (x+1,y+1)
  (x,y+1).

## Distant LOD (BSA listing)
- `meshes/terrain/tamriel/tamriel.L.X.Y.btr`: 2304/576/144/36 blocks for L = 4/8/16/32.
- `meshes/terrain/tamriel/objects/tamriel.L.X.Y.bto`: 515/151/48/0 blocks.
- `meshes/terrain/tamriel/trees/*.btt`: 329 blocks + `tamriel.lst`, not NIFs. Indexed since v1.4 as LOD kind 2 (OSKB
  billboard blocks, B6_FORMAT_NOTES.md).
- Textures: `textures/terrain/tamriel/tamriel.L.X.Y{,_n}.dds` (one pair per .btr) and the objects atlas
  `textures/terrain/tamriel/objects/tamriel.objects{,_n}.dds`.

## Region facts (grid coordinates)
- Riverwood map marker 0x000162A4: grid (5,-11), pos (21941, -44792, -140). Riverwood cells (EDID `Riverwood*`):
  x 3..6, y -13..-9.
- Whiterun city is in the separate worldspace `WhiterunWorld`, which shares Tamriel's grid. Whiterun marker
  0x000162CE is at (4,-2) and Dragonsreach at (6,0). The district cells span x 4..7, y -3..0. Whiterun Stables
  (Tamriel) is at (4,-3).
- Default region: x 0..11, y -13..0 (12 x 14 cells).

## B3 additions (wave 2)
- The cell building code now lives in `cell_build.{h,cpp}` (shared with the interior converter `cell_interior.*`).
  Exterior output is unchanged (the Tamriel refs CSV is identical before and after the refactor). The only
  difference is that cells with door links, lights or room/portal markers get an OSKX side table and
  `OSK_CELLF_HAS_EXT` (see `shared/include/osk/cell_ext.h`).
- **Parent worldspaces:** WRLD WNAM = parent, PNAM = use-parent flags (0x01 land, 0x02 LOD, 0x04 map, 0x08 water,
  0x10 climate, 0x20 image space, 0x40 sky cell), DATA = flags (0x01 small world, 0x08 no LOD water, 0x80 seen on
  WhiterunWorld = 0x89). With PNAM 0x01 (or no DNAM) the default land/water heights come from the parent; terrain
  uses the parent's LAND at the same grid (keys and header carry the parent world id); with 0x02 the LOD index
  references `meshes/terrain/<parent>/...`. `OskWorldHeader.flags` = DATA flags, `reserved[0]` = parent world,
  `reserved[1]` = PNAM, `reserved[2]` = LOD world.
- Without `--out`, `osk-world --world X` writes `world_<x minus "world">.osk` (WhiterunWorld → world_whiterun.osk) and
  `<x>_meshes_needed.txt`/`<x>_textures_needed.txt`, so converting other worlds no longer overwrites the Tamriel lists.
- REFR XRDS can be negative (2474 light refs in all interiors). Such values are ignored (base radius kept).
