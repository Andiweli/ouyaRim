# OSKH collision (Agent B4)

`osk-collision` (tools/oskc/main_collision.cpp, collision.{h,cpp}) converts the Havok collision of Skyrim LE
NIFs into `collision.osk`: one OSKH payload per mesh (format: `docs/collision/collision_format.h`).

    osk-collision --default-set            # meshes_needed.txt + meshes/architecture/whiterun + meshes/landscape
    osk-collision --prefix meshes/clutter  # any prefix / --list / --all
    osk-collision --dump architecture/whiterun/wrcitywalls/wrwallstr01.nif   # per-object debug print

## Payload = F's runtime structure, built by F's code
Each part is the exact `OskColShape` blob produced by `engine/game/collision.c::osk_colshape_build()` (compiled
into the converter), followed by an `OskColShapeExt` (materials, part chain) referenced from
`OskColShape.reserved`. The runtime can pass a part pointer straight to `osk_collision_add_instance()`.

**Position-independence verdict (OskColShape / OskColNode): YES, usable in place on Vita as emitted on the host.**
Checked: only u32/f32 members (no pointers, no size_t/long/enum members), sizeof 56 / 32 and alignof 4 on both
ABIs (static_asserts in collision.cpp), all internal references are byte offsets from the shape start, node/vertex
arrays 4-aligned, u16 indices 2-aligned, little-endian on both. The builder is deterministic (quickselect on a
fixed initial order). Caveats: (1) a shape is limited to 65535 vertices (u16 indices) -> the payload chains parts;
none of the 17,254 vanilla NIFs needs more than one part; (2) `reserved` is used as the extension offset
(proposed rename `ext_offset`, see Interface change requests); (3) the payload base must be 4-aligned
(pak payloads are 64-aligned).

## Extraction rules (verified on the data)
- Scene walk: B1's NIF walker records every NiCollisionObject on nodes/geometry with the owner's object-space
  transform (same root handling as the render mesh, so one REFR matrix places both). Collision under hidden nodes
  is kept (2 objects in all of Meshes.bsa); NiSwitchNode/NiLODNode only walk the active/highest child.
- Object space = OwnerWorld * scale(69.99124) * BodyT * (shape-local transforms). Scale **verified**: e.g.
  wrwallstr01.nif collision AABB x/y = [-512.0, 512.1] vs render [-512.0, 512.0], z min -776.9 vs -777.0.
- bhkRigidBodyT: translation Vec4 @52 and quaternion xyzw @68 (bhkRigidBodyCInfo2010, Havok units). Motion type
  @224 is hkpMotion (Havok 2010) numbering: 2 sphere inertia, 3 box inertia, 4 keyframed, 5 fixed -- verified by
  correlation over all bodies (L_STATIC always 5, L_ANIMSTATIC 4, L_CLUTTER mostly 2/3).
- bhkCompressedMeshShapeData: chunk vertex = u16 * error + chunk translation, then the chunk's bhkQsTransform
  (if index valid); per chunk strips first (odd triangles swapped), then a triangle list; big triangles use
  big vertices directly. Chunk material index -> chunk materials (havok material CRC + HavokFilter; a non-zero
  filter layer overrides the body layer). Bounds match render meshes on the large majority of meshes.
- bhkPackedNiTriStripsShape/hkPackedNiTriStripsData: subshapes own consecutive vertex ranges (material + filter).
- bhkNiTriStripsShape (legacy, 20 in all of Meshes.bsa): its NiTriStripsData vertices are in **game units**, not
  Havok units (treepineforestuprooted01.nif collision min [-1421 -299 -155] equals its render shape exactly).
- bhkConvexTransformShape/bhkTransformShape: 4x4 hkTransform stored column-major (translation = floats 12..14).
- Primitives: box exact (12 tris); sphere/capsule tessellated (8 segments around, 2 rings per hemisphere);
  bhkConvexVerticesShape triangulated from its face planes (vertices furthest along each plane normal, fanned).
  Convex radius (Havok's ~0.05-unit shell) is ignored.
- Phantoms (bhkSPCollisionObject / bhkSimpleShapePhantom = triggers) are skipped.
- All 17,254 NIFs in Skyrim - Meshes.bsa (+Update.bsa) parse with 0 failures and 0 bhk block-size mismatches
  (every parsed bhk block consumes exactly its block-size-table size).

## Player-solid layer policy (ColOptions, `--layers all`, `--keep-dynamic`)
Kept: UNIDENTIFIED(0), STATIC(1), ANIMSTATIC(2), TRANSPARENT(3), CLUTTER(4), TREES(9), PROPS(10), TERRAIN(13),
TRAP(14), GROUND(17), DEBRIS_LARGE(20), INVISIBLE_WALL(27), STAIRHELPER(31) -- **and only bodies whose motion type
is fixed (5) or keyframed (4)**: dynamic bodies (pushable clutter, props, weapons) are dropped because they are
separate movable objects in the game, not part of the static world.
Dropped: WEAPON, PROJECTILE, SPELL, BIPED, WATER, TRIGGER, NONCOLLIDABLE (hanging moss, cobwebs), CLOUD_TRAP,
PORTAL, DEBRIS_SMALL, acoustic/actor/projectile zones, GASTRAP, SHELLCASING, TRANSPARENT_SMALL(_ANIM), WARD,
CHARCONTROLLER, DEADBIP, BIPED_NO_CC, AVOIDBOX, COLLISIONBOX, camera/pick/line-of-sight layers, unknown (>46).
UNIDENTIFIED is kept because real solid statics use it (markarthcliff02.nif, fallen logs).
ANIMSTATIC (doors, gates, drawbridges) is baked in the NIF's bind pose; payloads flag it (OSK_COLX_HAS_ANIMSTATIC).

## Materials
Per triangle a u8 index into a per-payload table of SkyrimHavokMaterial CRCs (`u32`, e.g. 3741512247 is the most
common in Whiterun). The CRC -> name/footstep mapping is NOT hard-coded here: Skyrim.esm MATT records carry the same
"Havok ID" values; B3's records pass can export the table. 31 distinct CRCs in the default set.

## Validation report (collision_report.txt/.json)
Per mesh: havok/kept/output triangles, welded vertices, parts, bytes, collision vs render AABB and triangle counts,
layers kept/dropped, unsupported blocks; flags `collision_outside_render` (beyond render AABB by > max(32, 10%
extent)), `collision_smaller_than_render` (> max(64, 25%)), `more_collision_than_render_tris`, `no_render_geometry`.
Typical legitimate flags: city walls (tall invisible anti-climb collision on a TRANSPARENT body above the moss,
wrwallstr01: z to 733 vs render 245), stairs (ramps beyond the steps), trees/effects/campfires (collision only on
the trunk / base), meshes whose render geometry is in an inactive NiSwitchNode child.

## Runtime integration (app / world)
For a REFR with base mesh key K (OskCellRef): `e = osk_assets_find(osk_collision_key(K))`; if found, stream the
payload (one read, 4-aligned) and for each part (follow OskColShapeExt.next_part_offset until 0) call
`osk_collision_add_instance(world, part, ref.world /* same 3x4 as rendering */, cell_form_id, entity)`.
Keep the payload resident while instances reference it; remove with `osk_collision_remove_group(cell)`.
Share one payload between all refs of the same base mesh (refcount by key). Missing key = no collision.
