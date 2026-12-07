# Skinned meshes (Agent B4)

`osk-skin` (tools/oskc/main_skin.cpp, skin.{h,cpp}) converts skinned NIFs into OSKM payloads with
`OSK_VF_SKINNED` vertices plus the skin extension in `docs/skin/skin_format.h` (proposed contract).

    osk-skin --default-set                       # bodies, heads, hands, feet, iron armour, wolf, draugr -> actors.osk
    osk-skin --prefix meshes/actors --prefix meshes/armor   # anything else
    osk-skin "actors/character/character assets/malebody_0.nif" --palette 48

## Verified NIF facts (Skyrim LE, 20.2.0.7 / bsver 83)
- NiSkinPartition: per partition `u16 nv, nt, nbones, nstrips, nweights; u16 bones[]; u8 hasVmap; u16 vmap[];
  u8 hasWeights; f32 w[nv][nw]; u16 stripLens[]; u8 hasFaces; strips | tris; u8 hasBoneIdx; u8 idx[nv][nw];`
  **followed by one u16** (unknown) -- without it every multi-partition file desyncs (block-size table check).
- BSDismemberSkinInstance = NiSkinInstance (data, partition, skeleton root, bones[]) + u32 n + {u16 flags,
  u16 body part}[n], one entry per NiSkinPartition partition (male feet: flags 0x0101, part 37).
- **Inverse bind = NiSkinData bone transform * inverse(shape world)**, where shape world is the transform the
  converter bakes into positions. The NiSkinData *overall* transform must be ignored: in vanilla data it equals
  inverse(shape world) (e.g. feet: overall t = (0, 1.548, -120.344), shape t = (0, -1.548, 120.344)); applying it
  gives a constant ~120-unit error. Equivalently the game computes Bone * SkinToBone * v_local and ignores the
  shape transform.
- Check 1 (NIF nodes): sum_i w_i * NodeWorld_i * InvBind_i * p == p. 0.0000 units for bodies, hands, feet, heads,
  iron armour boots/gauntlets/helmets; up to 1.6 units where the NIF's bone nodes are not exactly in bind pose.
- Check 2 (reference skeleton, authoritative): same with the bind pose of `character assets/skeleton.nif`
  (`character assets female/skeleton_female.nif` for female meshes) or the creature's own skeleton.nif.
  Default set: male body/hands/feet/head/iron armour <= 0.004 units; female body/feet/head <= 0.003; female hands
  and gauntlets 3.4 units max (2.1 mean) vs the female skeleton; wolf 0.9 max (0.04 mean); draugr <= 3.9 max.
  All 5,216 skinned NIFs under meshes/actors, armor, clothes: 1683 < 0.01, 305 < 1, 196 < 5, 13 < 20 units, and
  3010 >= 20 -- the latter are head parts (2546 facegen/facegeom, hair, beards, faceparts, mouths: ~120 units =
  head height). See open issues.
- Partitions already respect <= 4 influences per vertex; max bones in one source partition: 60 (bear) over all
  5,216 meshes, 59 in draugr; no vertex had > 4 influences.

## Palette limit: 64 bones per draw (OSK_SKIN_MAX_PALETTE)
Measured with psp2cgc (sce_vp_psp2, -Wperf): a skinning vertex program with a dynamically indexed
`uniform float4 uBones[N*3]` compiles for N = 32, 48, 64, 80, 96 without warnings and the array is placed in the
vertex default uniform buffer: GXP header field @0x64 (default uniform buffer size in 32-bit words) = 16 + 12*N
(400 for N=32, 1168 for N=96). So the palette lives in memory, not SA registers, and the limit is per-draw upload
cost (48 bytes/bone copied into the vertex ring each draw) rather than a hardware cap. 64 covers every vanilla
partition (max 60) so no partition is split (3 KB upload worst case); smaller limits (`--palette 32`) split
partitions by triangles. Hardware cost per draw is unmeasured (no real Vita).

## Layout summary (see skin_format.h)
OSKM header `reserved[0]` -> OskSkinHeader; `flags |= OSK_MESH_F_SKINNED`. One submesh per (partition, palette
split), never merged (keeps dismember body parts addressable for equipment slots: 30/130/230 head, 32 body,
33 hands, 34 forearms, 37 feet, 38 calves, 143 ears ...). Per mesh bone: u64 name hash, 3x4 inverse bind, name.
Per submesh: palette range into a u16 mesh-bone array, body part id, partition flags. Vertex bone indices are
palette-local (u8), weights u8 summing to 255 (largest-remainder rounding; max error 0.003).

## Bone binding contract with F2 (OSKS skeletons)
`bone_hash = osk_fnv1a64(exact node name bytes, strlen, OSK_FNV64_OFFSET)` -- case-sensitive, no normalisation,
e.g. "NPC L Thigh [LThg]". At load the runtime maps each mesh bone hash to the skeleton bone index once
(unknown hash -> log + bind to the skeleton root). Skin matrix = SkeletonModelPose[bone] * inv_bind[mesh bone],
model space = the NIF root / actor root space ("NPC Root [Root]" parent).

## Runtime integration
Load like any OSKM (one read). GPU: same vertex stream; attributes aBoneIdx (U8 x4, not normalised) @24 and
aWeights (U8N x4) @28. Per draw: gather palette -> 3 float4 rows per bone into the vertex default uniform buffer.
Hide submeshes by body part when equipment covers the slot (ARMA/ARMO biped flags, B3 records).
