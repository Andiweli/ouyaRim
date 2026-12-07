# B1 converter notes: verified facts (for INTERFACES.md "Format notes")

Everything below was checked against code (vitaGL) or measured on the Skyrim LE data with the tools in
this directory. Items marked UNVERIFIED still need confirmation on Vita3K / hardware by the renderer.

## OSKT / GXM texture layout (texture.cpp)
Source: `~/OpenSK-Vita-refs/vitaGL/source/utils/gpu_utils.c` (`gpu_alloc_compressed_texture`,
`dxt_compress`, `gpu_get_compressed_mip_size/mipchain_size`) and `utils/texture_swizzler.cpp`.
- UBC1/2/3 (DXT1/3/5) blocks are copied byte-for-byte from the DDS (no recompression).
- A UBC level is swizzled exactly like an uncompressed texture of (w/4)x(h/4) "texels" of 8 bytes (UBC1/UBC4)
  or 16 bytes (UBC2/3/5). vitaGL does this with `sceGxmTransferCopy(..., RAW64/RAW128, LINEAR -> SWIZZLED)`.
- Swizzle of element (x, y) in a POT w x h grid: `m = min(w,h)`, `k = log2(m)`,
  `index = ((major >> k) << 2k) | morton(x & (m-1), y & (m-1))`, where major = x if w > h else y, and the
  Morton code puts **y bits in even positions (bit 0, 2, ...) and x bits in odd positions (1, 3, ...)**.
  Equivalent to vitaGL `dxt_compress`: iterate Morton code d over the max(w,h)^2 square, x = odd bits,
  y = even bits, skip codes outside the rectangle. Host test compares both for all POT sizes 1..64.
- Mip chain: largest level first, tightly packed, no per-level alignment. Level i is max(1, w>>i) x
  max(1, h>>i) texels = max(1, ceil(w_i/4)) x max(1, ceil(h_i/4)) blocks (2x2 and 1x1 levels are one full
  block). Each level is swizzled independently using its own block grid.
- Mip-tail property holds by construction: the bytes of the chain starting at level k are identical to a
  texture converted with level k as its base (host test checks byte equality). UNVERIFIED on hardware:
  that `sceGxmTextureInitSwizzled(base + mip_offset[k], fmt, w>>k, h>>k, mips-k)` samples it correctly.
- RGBA8 (uncompressed DDS, rare: 191 of 18,580 files): POT -> per-texel Morton swizzle with the same rule;
  box-filtered mips generated when the source has none. R in byte 0 (`U8U8U8U8_ABGR`).
- NPOT (none in the vanilla LE Textures.bsa): LINEAR layout, single level, row pitch = ALIGN(w, 8) texels
  (vitaGL `VGL_ALIGN(w, 8)` linear stride). UNVERIFIED for compressed linear.
- Cube maps: 6 faces face-major (+X, -X, +Y, -Y, +Z, -Z, DDS order), each a full chain; face_size = chain.
- Size caps (max level-0 dimension) by dropping top mips: default 512, HERO (actors/characters/weapons/armor/
  faces) 1024, ARCH 512, TERRAIN (textures/landscape) 512, FOLIAGE 512, LOD (textures/terrain, lod) 256,
  object LOD atlases (textures/lod) 512, NORMAL (*_n, *_msn) 256, UI (textures/interface) unlimited.
  Vanilla LE: every DDS > 64 px has a mip chain, so no texture missed its cap.

## NIF (nif.cpp), measured over all 22,504 NIFs in Skyrim - Meshes.bsa: 0 parse failures, 0 block-size mismatches
- Header: user 12, bsver 83; three ExportStrings (u8 len incl. NUL); block size table always present.
- NiAVObject flags are u32 (bsver > 26); no property list (bsver > 34); rotation stored row-major for column
  vectors (p' = R*s*p + t, OpenMW convention).
- NiGeometry (20.2.0.7): material data = u32 count, names[count], extra[count], s32 active, u8 needs-update,
  then shader ref + alpha ref.
- NiGeometryData (bsver 83) HAS a u32 "Material CRC" right after the BS vector flags (verified via the block
  size table on every file). UV set count = vector flags & 1, tangents present when flags & 0x1000.
- Tangent arrays: nif.xml "Tangents" is dP/dv and "Bitangents" is dP/du. Measured over 3.3M vertices:
  mean dot(computed dP/du, "Bitangents") = 0.992, dot(.., "Tangents") = -0.001. The converter uses the
  NIF arrays with that mapping (OSK tangent = dP/du, w = sign(dot(cross(N,T), dP/dv))).
- BSLightingShaderProperty: the u32 shader type precedes the NiObjectNET fields. Default Skyrim flags have
  Own_Emit (flags1 bit 22) and Vertex_Colors (flags2 bit 5) set; GLOW is only emitted for a glow map or a
  non-black emissive.
- Vanilla meshes contain broken UVs on a few vertices (e.g. -132282 in wrguardhouse01.nif); they are clamped
  to +/-65000 (finite half) and listed in the report.
- .btr (terrain LOD): vertex coordinates are LOCAL to the block's south-west corner (0..level*4096); the
  NiTriShape "land" has BSLightingShaderProperty + UVs; extra shapes without a shader are flat LOD water
  planes (emitted as OSK_MAT_WATER / OSK_SHADER_WATER). .bto (object LOD): vertex coordinates are WORLD space.
  Both are converted as OSK_SHADER_LOD with the normal map dropped (STATIC format).

## OSKM (mesh.cpp)
- One vertex format per mesh: STATIC_NM if any material has a normal map (all vanilla lit statics do),
  else STATIC. Positions: bias = AABB centre, scale = half-extent/32767 per axis, q in [-32767, 32767];
  error <= scale/2 per axis plus float ulp at large coordinates (.bto world coordinates ~1.5e5: ulp 0.016).
- Materials are deduplicated bytewise; geometries with identical materials are merged; batches > 65535
  vertices split greedily by triangle; per submesh: meshopt vertex cache -> overdraw (1.05) -> vertex fetch.
- Header bounds = union(source AABB, dequantised AABB); spheres from the AABB centre over dequantised verts.
- Proposed flag: bit 16 of OskMaterial.flags = model-space normal map (none in the converted set).
