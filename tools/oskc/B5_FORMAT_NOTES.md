# B5 converter notes: contract v1.3, sky assets, coverage (2026-12-08)

Facts below were measured on the user's Skyrim LE install with `osk-nifdump` (new debug tool:
`build/host/tools/oskc/osk-nifdump [--skinned] [--blocks] meshes/x.nif`). No Bethesda bytes are in the repo.

## What caused the visible artefacts
- **Black/coloured rings, arrows, bars, beams, horse/driver silhouettes** are shapes named `EditorMarker`
  (Creation Kit previews). Every E2 case is one: `effects/fxbirdflockfleepine.nif` [386], `effects/fxpinedroppings.nif`
  [46], `sky/clouddistant01.nif` [21] (the orange beam), `critters/fchawk/fchawkwithnest.nif` [65],
  `furniture/cart/cartfurnhorse01.nif` [3]. They are untextured BSEffectShader shapes with
  flags1 0x80000000 / flags2 0x21. Skyrim never draws them, so the converter now **drops** them (327 shapes in the
  region; 90 meshes have nothing else left and are listed in `meshes_nonrender.txt`; osk-world turns refs to those
  meshes into OSK_REFF_MARKER).
- **Campfire heat shimmer**: `campfire01landburning.nif` [4] is a BSLightingShader with flags1 0x82418309 (bit 15
  Refraction) and diffuse == normal (`effects/vaportilenormal_n.dds`). Flag `OSK_MAT_REFRACTION`.
  Bit 16 (Fire_Refraction) alone is on real surfaces (`clutter/ingredients/wispcrystal01.nif`, Nocturnal goo), so it is
  ignored. 32 refraction-only materials in the region (torches, forges, campfires, beehive heat, Eye of Magnus rings).
- **Opaque cloud domes**: `sky/clouddistant0*.nif` effect shapes use Use_Falloff + Soft_Effect + palette alpha
  (`textures/sky/skyrimcloudlut.dds`) + Effect_Lighting, e.g. clouddistant01 falloff start 1.0 / stop 0.342 (cos 70°),
  opacity 1 -> 0, soft depth 2048. All of these are now in OskMaterial (see mesh.h v1.3).
- **NiPSysMeshEmitter source shapes** (5 in the region) are dropped too. Particle systems were never converted.

## Contract v1.3 (shared/include/osk/mesh.h, skin.h)
Layout sizes are unchanged. The `[v1.3]` comments in the headers are normative. Summary:

| field / flag | meaning |
|---|---|
| `OSK_MAT_REFRACTION` (bit 17) | refraction-only. Skip unless there is a distortion pass. `env_scale` = refraction strength |
| `OSK_MAT_EFFECT_FALLOFF` (18) | `specular[0..3]` = start, stop (cosines vs abs(N·V)), start opacity, stop opacity |
| `OSK_MAT_SOFT_EFFECT` (19) | soft-particle depth fade over `param_h[0]` units |
| `OSK_MAT_EFFECT_LIT` (20) | `effect_lighting` (0..255) blend toward scene lighting |
| `OSK_MAT_PALETTE_COLOR` / `_ALPHA` (21/22) | greyscale -> palette, palette texture = `env_mask_key` |
| `OSK_MAT_SOFT_LIGHT` / `RIM_LIGHT` (23/24) | lit: `param_h[0]` = LightingEffect1 (wrap), `param_h[1]` = LightingEffect2 (rim power); values always stored |
| `OSK_MAT_SHADER_ANIM` (25) | shader property has a controller (UV scroll / fades); stored values = rest state |
| `effect_lighting`, `sky_object`, `sky_layer`, `u16 param_h[2]` | replace `reserved_b[3]` + `reserved` |
| `OSK_SUBMESH_ANIMATED` (1) | self-animating controller on the shape or an ancestor (not door/chest sequence managers). Informational |
| `OSK_SUBMESH_SKIN_BAKED` (2) | skinned shape in a static NIF baked at the bind pose (pines, banners, cobwebs) |
| `OSK_SUBMESH_BILLBOARD` (0) | now set (244 shapes) |
| `OskSkinHeader.skel_bone_offset`, `skeleton_key_lo/hi` | OSKS bone index per mesh bone (0xFFFF = absent), resolved offline |

LOD: `.btr`/`.bto` materials now keep their normal map (`normal_key`) with `OSK_MAT_MODEL_SPACE_NORMALS`, and the mesh
stays OSK_VF_STATIC (4562 LOD normal maps; there were 0 before). The runtime no longer has to build
`textures/terrain/<ws>/<ws>.L.X.Y_n.dds` from the block name. `textures/terrain/<ws>/objects/<ws>.objects{,_n}.dds` is
capped at 1024 (TexOptions::lod_objects_atlas_cap): the diffuse is 2048 DXT3 -> 1024 UBC2 and the _n is 1024 UBC1.

## Sky assets (for the renderer, E3)
All in `meshes.osk` (OSK_ASSET_MESH, key `osk_path_key(path)`). Material class OSK_SHADER_SKY, flags SKY | NO_ZWRITE
| VERTEX_COLOR, `sky_object` from BSSkyShaderProperty:

| key | content |
|---|---|
| `meshes/sky/atmosphere.nif` | sky dome, 1 submesh, 325 verts, `sky_object` 2, no texture: vertex colours only. Skyrim tints it with the WTHR sky upper / horizon / lower colours |
| `meshes/sky/clouds.nif` | 29 submeshes = 29 cloud layers, `sky_layer` 0..28 in submesh order, `sky_object` 3, no texture in the NIF (comes from the weather: `OskEnvCloud.texture_key`, matched by `OskEnvCloud.layer == sky_layer`). That shape index == WTHR layer (`00TX`..`L0TX`) is inferred from the count (29 = 29), not verified in game |
| `meshes/sky/stars.nif` | 4 submeshes, `sky_object` 5: constellations 01/02, galaxy, stars (`textures/sky/skyrimconstellations0{1,2}.dds`, `skyrimgalaxy.dds`, `skystars.dds`) |
| `meshes/sky/da05bloodmoon.nif` | quest moon (moon shadow `sky_object` 7 + effect quads) |
| `meshes/sky/clouddistant0*.nif`, `cloudshape0*.nif`, `inv_cloudshape*` | distant cloud statics placed as world refs: EFFECT materials with falloff / soft / palette alpha |

The weather textures (`env_textures_needed.txt`: 12 sky/cloud textures + `textures/black.dds`) are in `textures.osk` and
use their normal path keys. The sun (`textures/sky/sun.dds`) and sun glare (`sunglare.dds`) have no mesh in LE
`meshes/sky` (presumably engine-generated quads; not verified). Masser and Secunda (`textures/sky/masser_*.dds`, `secunda_*.dds`) likewise have no mesh and are
not converted yet.

## Coverage
- `osk-mesh` now converts the Tamriel, interiors and WhiterunWorld lists plus `meshes/sky`: 7995 requested, 7902
  converted, 0 failed, 3 without geometry.
- **Skinned shapes in static NIFs** used to be dropped. That included every `treepineforest*` (the most common tree in
  the region; 730 refs had placeholder spheres), banners and cobwebs. They are now baked at the skin **bind pose**
  (579 shapes). The NIF's own node pose differs from bind by up to 1273 units for pines and 94 for banners
  (`meshes_report.txt` lists 58 such meshes). It is measured but not applied (`--skinned-node-pose` applies it), because
  it is unverified and the bind pose renders correct-looking pines in osk-view.
- Placeholder (estimated) reference spheres after the rebuild: Tamriel 730 -> 2, WhiterunWorld 20 -> 9
  (`clutter/stockade/stockadebarricade01.nif`, which has no static geometry), interiors 257 -> 0.
- `actors.osk`: 39 skinned meshes (body / hands / feet / heads, iron armour, farm clothes, wolf, draugr). Every bone
  resolves against its OSKS skeleton (character male/female, wolf, draugr): 0 unresolved.

## Requests for runtime agents
1. **E3 / gfx**: skip `OSK_MAT_REFRACTION` until a distortion pass exists. Apply `EFFECT_FALLOFF` (per vertex is
   enough), `SOFT_EFFECT` (needs depth: approximate with the falloff alone if no depth texture), `PALETTE_ALPHA/COLOR`
   (palette = `env_mask_key`), and `EFFECT_LIT`. Use `param_h` for foliage wrap (`OSK_MAT_SOFT_LIGHT`) in place of the
   assumed 0.5 constant.
2. **E3 sky**: draw `atmosphere.nif` with the WTHR colours, `clouds.nif` submesh i with the weather's cloud layer i
   (texture, colour, alpha, scroll), and `stars.nif` at night. All have depth write off, are drawn first, and follow
   the camera.
3. **Runtime / anim**: use `OskSkinHeader.skel_bone_offset` when `skeleton_key` matches the actor's skeleton.
   Otherwise fall back to the `osk_anim_name_hash` lookup.
4. **World (D)**: refs to editor-only meshes are now OSK_REFF_MARKER. If game logic used the furniture marker meshes
   (e.g. `cartfurnhorse01`) for interaction, keep the ref, just do not draw it.
5. **E2**: `scripts/visual_capture.sh` `riverwood_wide` (z 1400) now looks out from inside a pine canopy, because the
   pines render now. Move that viewpoint.
