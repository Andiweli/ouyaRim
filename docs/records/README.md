# B3 game-data converter: interiors, doors, WhiterunWorld, records

Owner: Agent B3 (wave 2). Proposed format headers (not contract files yet):

- [`osk/cell_ext.h`](../../shared/include/osk/cell_ext.h): per-cell side table **OSKX** (lighting, door links, full light data,
  rooms/portals/occluders).
- [`osk/records.h`](../../shared/include/osk/records.h): gameplay record tables **OSKR** (`records.osk`), with C11 lookup helpers
  (`osk_rec_find`, `osk_rec_list`, `osk_rec_edid_hash`).

Everything was checked against Skyrim LE (Skyrim.esm + Update.esm). Host tests use synthetic records only
(`tests/oskc_records_test.cpp`, `tests/oskc_world_test.cpp`).

## Outputs (`/Users/jwalr/OpenSK-Vita-data/`)

| File | Tool / script | Content |
|---|---|---|
| `interiors.osk` | `scripts/convert_interiors.sh` (`osk-world --interiors`) | 11 benchmark interiors: OSKC + OSKX each |
| `interiors_meshes_needed.txt`, `interiors_textures_needed.txt` | same | 1473 meshes; 924 textures (texture slots read from the NIFs in the BSAs) |
| `interiors_report.txt`, `interiors_refs.csv` | same | per-cell stats, bounds, entry point, lighting, door links |
| `world_whiterun.osk` | `scripts/convert_whiterun.sh` (`osk-world --world WhiterunWorld`) | 16 cells x 4..7, y -3..0 + terrain (from Tamriel) + world index + OSKX |
| `whiterunworld_{meshes,textures}_needed.txt`, `world_whiterunworld_report.txt` | same | lists/report (the Tamriel lists are no longer overwritten by other worlds) |
| `world_tamriel.osk` | `scripts/convert_world.sh` | unchanged refs (identical CSV) + now OSKX side tables for 45 cells |
| `records.osk`, `records_report.txt` | `scripts/convert_records.sh` (`osk-records`) | 26 tables, 6.6 MB |

`osk-world --list-interiors` prints every interior cell; `--all-interiors` converts all 590 (400,482 refs, 44.5 MB,
3.6 s, 976 door links, 0 unresolved).

## Keys

| Payload | Key | Pak type |
|---|---|---|
| interior cell | `osk_synth_key(OSK_ASSET_CELL, 0, cell_form_id, 0)` (world.h) | CELL |
| cell side table | `osk_synth_key(OSK_ASSET_RECORDS, 'CEXT', (u32)cell_key, (u32)(cell_key >> 32))` | RECORDS |
| record table | `osk_synth_key(OSK_ASSET_RECORDS, 'RTAB', table_fourcc, 0)` | RECORDS |

FourCCs are `OSK_FOURCC(a,b,c,d)` (little-endian, same as the ESM record tag). The OSKC header gets
`OSK_CELLF_HAS_EXT` (bit 15) when a side table exists; interiors always have one.

## Interiors

- Selection: CELL records outside any WRLD with DATA bit 0x1, winners only.
- Refs: every winning, non-deleted REFR in the cell's persistent + temporary groups, classified exactly like exteriors
  (shared code `tools/oskc/cell_build.cpp`). ACHR (actors), NAVM, PGRE/PHZD are counted, not converted.
- Bounds: union of the rendered refs' world spheres (no grid square). Placeholder sphere radius for interiors is
  1024 per unit scale (exteriors: 4096) when `meshes.osk` lacks the mesh; 4759 of 10179 rendered refs are still
  placeholders because B1's `meshes.osk` only covers the exterior list. **Re-run after B1 converts
  `interiors_meshes_needed.txt`.**
- Lighting: XCLL and LGTM DATA share one 92-byte layout (verified on LGTM 0x3128B and BleakFallsBarrow01):
  ambient @0, directional @4, fog near colour @8, fog near @12, fog far @16, directional rotation XY/Z as s32 degrees
  @20/@24, directional fade @28, fog clip @32, fog power @36, directional ambient (6 colours) + specular + fresnel
  @40..71, fog far colour @72, fog max @76, light fade begin/end @80/@84, inherit flags @88. LGTM keeps the
  directional-ambient block in a separate 32-byte DALC. Inheritance: no XCLL means everything comes from LTMP;
  otherwise only the groups whose XCLL @88 bits are set (e.g. Sleeping Giant Inn: 0x9F). The OSKC header carries the
  resolved ambient/directional/fog colours + near/far; everything else is in `OskCellLighting`.
- Lights: `OskCellLight` as in exteriors (radius = REFR XRDS when > 0, else LIGH DATA radius; colour rgb; [3] = low
  byte of the LIGH flags; fade = FNAM). `OskCellLightExt` (parallel array) keeps the full flags (shadow types
  0x400/0x800/0x1000), falloff exponent, FOV, near clip, flicker/pulse parameters and the REFR XLIG override
  (fov offset @0, fade offset @4 (added to fade), end-distance cap @8, shadow depth bias @12).
  **XRDS ≤ 0 occurs** (63 lights in the benchmark set, e.g. -42.4 on DefaultTorch01NS_Fast refs): ignored, meaning unknown.
- Rooms/portals (for portal culling later): RoomMarker refs (base 0x1F) carry identical XMBO and XPRM bounds,
  XRMR (u8 linked-room count, u8 flags), XLRM (linked room refs) and optionally LNAM (room lighting template).
  PortalMarker refs (base 0x20) carry XPRM (type 3) and XPOD (origin room, destination room). Stored as
  `OskCellPrim` with the world matrix. Whether XPRM bounds are half or full extents is **not verified**.
  BleakFallsBarrow01 has 34 rooms + 21 portals, HelgenKeep01 34 + 24, Dragonsreach 7 + 6; houses/inns have none.

## Doors (OskDoorLink)

DOOR refs with XTEL (32 B: destination door REFR, pos[3], rot[3], u32 flags, bit 0 = no alarm). The destination
cell is the CELL that holds the destination door: interior → `osk_synth_key(CELL, 0, cell, 0)`; exterior → the grid
of the XTEL position in the destination door's worldspace (all 656 exterior destinations in Skyrim.esm sit in a
persistent world cell, so the grid must come from the position; flag `DEST_PERSISTENT_CELL`). `dest_pos/rot` is where
the player is placed. Runtime: on activation, stream `dest_cell_key` (+ its OSKX), place the player at `dest_pos`
with yaw `dest_rot[2]`, and switch exterior/interior mode by `OSK_DOORLINK_DEST_INTERIOR`.
Exterior cells get the reverse links (Tamriel region: 19 links; WhiterunWorld: 37).

## WhiterunWorld (task 2)

WRLD 0x1A26F (winning in Update.esm): WNAM parent = Tamriel, PNAM = 0x7F (use parent land, LOD, map, water,
climate, image space, sky cell), DATA = 0x89. Converted with region x 4..7, y -3..0 (16 cells, 1650 refs, 1101
rendered, 531 LOD entries). Converter behaviour (documented in `tools/oskc/world_FORMAT_NOTES.md`):
- Default land/water heights come from the parent (-27000 / -14000) when PNAM has 0x01 or the child has no DNAM.
- Terrain: with PNAM 0x01 the cells use Tamriel's LAND at the same grid, keyed/tagged with Tamriel's world id
  (so the world_tamriel.osk terrain keys are identical). WhiterunWorld's own 7 LAND records are ignored: 6 of them
  decode to exactly Tamriel's height ranges; (4,-3) differs slightly (-4808..-3600 vs -4800..-3664). That the game
  draws the parent LAND is an assumption consistent with these numbers, not proven.
- LOD index: with PNAM 0x02 it references the parent's blocks (`meshes/terrain/tamriel/...`).
- `OskWorldHeader`: `flags` = WRLD DATA flags, `reserved[0]` = parent world, `reserved[1]` = PNAM flags,
  `reserved[2]` = world whose LOD blocks are referenced.

## Records (records.osk)

Tables (rows): GMST 1598, KYWD 836, MOVT 92, RACE 99, NPC_ 5119, WEAP 2484, ARMO 2762, AMMO 35, MISC 371, KEYM 334,
BOOK 821, ALCH 363, INGR 94, SLGM 17, CONT 436, OTFT 481, LVLI 3075, LVLN 527, FACT 1085, CLAS 138; EDID/EDHX/FDIR
20767 each; pools STRP 670 KB, EDST 503 KB, STRL (book texts) 2.2 MB. Total 6.6 MB, converted in about 0.2 s.

Validation (`records_report.txt`): every stored form reference is checked against the load order (0 unresolved,
with a per-field histogram of target record types, e.g. NPC_.PKID → PACK, LVLI.LVLO → 12 types); every localized
string lookup is checked (0 failures; ids of 0 counted separately); model/skeleton paths are checked against the BSA
listing (8 of 8274 model paths missing in the archives, e.g. `meshes/clutter/coinbaglarge.nif`). EDHX and GMST name
hashes: 0 collisions. FaceGen geometry exists for 2547 of 5119 NPCs (path stored only when present).

Dump tool examples:

```
build/host/tools/oskc/osk-records dump --edid IronSword       # WEAP 0x00012EB7: damage 7, speed 1, reach 1, skill 6 ...
build/host/tools/oskc/osk-records dump --form 0x0002BF9F      # Hadvar: race, class, outfit, factions, inventory, face paths
build/host/tools/oskc/osk-records dump --gmst fJumpHeightMin  # 76
build/host/tools/oskc/osk-records dump --table LVLI --limit 5
build/host/tools/oskc/osk-records dump --stats
```

Known gaps: WEAP DNAM flags offset (@12) is unverified; NPC level is `level mult × 1000` when ACBS flag 0x80 is set
(stored raw); RACE movement types are often absent (0 = engine default); SPEL/MGEF/PERK/PACK/ARMA/HDPT/ENCH tables
are not converted yet (references to them resolve in the load order but have no table in records.osk).
