# E2 — reference renderer and visual fidelity, wave 2 (2026-12-08)

## What osk-view models now
`tools/oskview/` is a CPU mirror of the Vita shading model. The maths is in `shade.h`, and each function names the
Cg function it mirrors.

| Vita program pair | osk-view path | notes |
|---|---|---|
| lit_v + lit_f / lit_at_f | P_LIT | ambient (3x4 directional) + emit + sun·sat(N·L), × vertex colour, alpha = tex.a·vc.a·mat.alpha, alpha test `a <= ref` discards |
| foliage_v + lit_at_f | P_FOLIAGE | + soft-light wrap term. **Wrap is assumed 0.5** (`--foliage-wrap`), because the converter drops LightingEffect1. Vertex alpha is not opacity. Sway is rendered at t = 0 (no offset) |
| litnm(_spec)_v + _f | P_LITNM | near tier (submesh sphere within `--near-radius`, default 4096), tangent-space sun from STATIC_NM tangents (b = n×t·sign), per-pixel N·L, ambient from the vertex normal, Blinn-Phong spec × normal-map alpha for SPECULAR materials |
| lod_v + lit_f | P_LOD | .bto objects (vertex alpha ignored) |
| lodmsn_v + lodmsn_f | P_LODMSN | .btr terrain with the model-space LOD normal map (E's swizzle `n = 2·tex − 1`, dot with the sun pre-swizzled to (x, z, y)) |
| terrain_v + terrain_f | P_TERRAIN | base + 4 layers, vertex colour, **24 repeats/cell** (TERRAIN_UV.md) |
| effect_v + effect_f / effect_add_f | P_EFFECT(_ADD) | tex × vc × EMIT, alpha-blended in a sorted pass (back-to-front by submesh sphere, the gfx sort granularity), full NiAlphaProperty blend functions, additive effects fade by fog |
| water_v + water_f | P_WATER | flat normal (no water normal texture or WATR data yet), fresnel alpha. Used for cell water planes (HAS_WATER at water_height) and .btr LOD water shapes |
| sky_v + sky_f | `sh_sky` | BlendColor gradient (upper / horizon / lower from WTHR) with **analytic weights** (no dome mesh is converted), analytic sun disc and glow. No clouds |
| all fragment programs | | Skyrim fog per vertex: `min(pow(sat(len·y − x), power), max)` with len = length(clip.xyz), D3D z ∈ [0, w], near/far colours; colour-grade 3x4 after fog |

Frame constants come from `<data>/env_dump.txt` (osk-env, branch t3/weather-sky-runtime): `--weather EDID --hour H`
supplies fog distance/power/max (day/night), fog near/far colours, sunlight, DALC → 3x4 ambient, sky colours, and the
4 IMGS blended by time of day (saturation, brightness, contrast, tint → grade matrix; sunlight scale × sun colour).
Assumptions that are flagged in code: contrast pivot 0.5 (`--grade-mid`; Skyrim pivots on the adapted average
luminance), Reinhard not applied, analytic sun direction for `--hour` (otherwise app.c's default direction),
time-of-day curve (climate windows 5.5–10 / 16–20.5 split in halves).

Camera: mirrors game/camera.c (`--fov` = fDefaultWorldFOV, horizontal at 4:3, Hor+, near 15).

Distant LOD: a quadtree over the world index's .btr/.bto blocks. A block splits when its block-centre distance is
below 20480 (L8 → L4) or 32768 (L16 → L8), and L32 always splits; the split needs all 4 children. Triangles whose
centroid is in a loaded cell are culled. The distant mountains, Bleak Falls Barrow and Whiterun/Dragonsreach (LOD)
appear in the renders.

Debugging: `--pick X Y` prints the mesh, submesh, ref, program, material flags, textures and emissive of the
surface at a pixel. `--stats` prints triangles per program and skip counts. `--measure-tiling GX GY` runs the
terrain UV experiment.

## Opaque purple mesh: found
`meshes/clutter/woodfires/campfire01landburning.nif` submesh 0 (ref 00035F48). It's a BSLightingShader whose
diffuse **and** normal are `textures/effects/vaportilenormal_n.dds`: the refraction heat shimmer. Skyrim draws it as a
screen-space distortion, never as a surface. osk-view now skips materials with diffuse == normal (counted:
"refraction shimmer"). The proper fix is converter request 2.

## Other artefacts found and handled (all skips are counted in `--stats`)
- Yellow arrows and lines in the sky, and white bars: `effects/fxbirdflockfleepine.nif` and `effects/fxpinedroppings.nif`.
  These are BSEffectShader shapes **without NiAlphaProperty** (particle emitters / animated one-shots). The same
  category covers the untextured orange beam (`sky/clouddistant01.nif` sub 1) and the hawk path
  (`critters/fchawk/fchawkwithnest.nif` sub 2). All are skipped.
- Orange horse and driver silhouettes next to carts: untextured effect shapes in `furniture/cart/cartfurnhorse01.nif` /
  `cartfurndriver01.nif` (furniture previews). Skipped (effects with no texture).
- White LOD water patches: `.btr` water shapes (no shader) now use the water program.

## Benchmark captures (osk-view, 960x544, 12:00)
`/Users/jwalr/OpenSK-Vita-data/captures/reference/20261208/{riverwood_centre,riverwood_wide,riverwood_bridge,
whiterun_approach,valley_west_riverwood,mountain_west}_h12.png`, each with a `.txt` (command + output). Produced by
`scripts/visual_capture.sh [--hour H] [--weather EDID]`. Helgen, the pine forest (2,−19) and Bleak Falls (−1,−11)
are outside the converted region (x 0..11, y −13..0). In-region stand-ins are named in the script. Eye height 128
is assumed until it's measured in game.
Diff tool: `build/host/tools/img-diff A.png B.png [--resize] [--heatmap d.png] [--regions file]` → PSNR, SSIM-lite
(8x8 luma blocks), per-channel MAE, and per-region mean colour with CIE76 ΔE.

## Remaining visual discrepancies vs Skyrim (honest, biggest first)
1. **Distant cloud sheets** (`meshes/sky/clouddistant0*.nif`, persistent statics at z 5–19k) show as opaque white
   domes around the mountains. BSEffectShader falloff (view-angle opacity) and soft depth fade are dropped by the
   converter, so they cannot fade at the edges.
2. **No tree LOD (.btt) and no grass**: the hills around Riverwood are bare beyond the loaded cells, and the near
   terrain has no grass. This is the biggest silhouette and colour difference in every wide shot.
3. **LOD object atlas** `tamriel.objects.dds` is downscaled 2048 → 256, so LOD buildings (Dragonsreach seen from the
   plains) render as a pale smear.
4. **Exposure / tonemap**: the scene is LDR with sun × IMGS sunlight scale, and no Reinhard, eye adaptation or
   bloom. The contrast pivot is a guess (0.5). Skies are saturated teal (WTHR sky colour × grade). Not yet compared
   with a PC capture.
5. **Sky**: analytic gradient weights (no dome mesh), no clouds, no sun glare texture.
6. **No shadows** (by design in v1). Sun direction for `--hour` is analytic.
7. **Ambient**: the DALC values have z− (down) brighter than z+ (up) in SkyrimClearFF (191,214,221 vs 85,141,149).
   Used as labelled, but it makes undersides bright. Verify the dump's axis order against UESP before trusting it.
8. **Suspected near/mid tier seam**: the litnm/lit tier is chosen per submesh. An early framing with the camera
   inside a cliff showed a hard brightness step across one rock surface. The cause (tier switch vs submesh/terrain
   boundary) is not yet confirmed.
9. Water: placeholder WATR constants, flat normal, no reflections.
10. Foliage wrap value assumed. Tree sway not animated (static reference).

## Converter requests (tools/oskc, for B1/B2)
1. `nif.cpp` BSEffectShaderProperty parse: keep **falloff** start/stop angle and opacity (currently `r.skip(16)`), the
   **lighting influence** byte, and **soft falloff depth**. Add them to OskMaterial, for example by reusing
   `specular[4]` for effects (angles + opacities) and `reserved_b` (lighting influence). Without these, the cloud
   sheets and fog cards render as opaque domes.
2. `mesh.cpp` `convert_material`: add an OSK_MAT flag for **SLSF1_REFRACTION** (flags1 bit 15), or drop those
   submeshes. Also flag BSEffectShader shapes under NiParticleSystem / with controllers (emitters), and editor
   preview shapes. osk-view's name and alpha heuristics should not be what the runtime relies on.
3. `nif.cpp` BSLightingShaderProperty: keep **lighting effect 1/2** (soft-light wrap, rim power), which are read and
   discarded. These feed `OSK_M_PARAMS.zw`.
4. `mesh.cpp` `lod_drop_normal_maps`: report says **4562 LOD normal maps dropped**. Keep LOD terrain _n (model space)
   and set OSK_MAT_MODEL_SPACE_NORMALS, so the runtime does not have to re-derive the key from the block name.
   osk-view currently builds `textures/terrain/<ws>/<ws>.L.X.Y_n.dds` itself. Those textures **are** present in
   textures.osk (none missing among the 90 terrain blocks in the riverwood_wide render).
5. `texture.cpp` class caps: `textures/terrain/tamriel/objects/tamriel.objects.dds` (and `_n`) needs ≥ 1024²
   (currently 256²). It is one atlas shared by every .bto.
6. `world_convert.cpp`: index **tree LOD .btt** (330 blocks; OskWorldLodEntry kind 2 is reserved). It needs a .btt
   parser to billboard instances (the format is not a NIF).
7. Sky: convert the dome `meshes/sky/atmosphere.nif` (or whichever the WTHR / sky references use) with vertex
   colours. Only cloud meshes are in meshes_needed today.
8. World refs: store XESP enable-parent (295 refs in region) so weather/quest-gated statics can be hidden.
9. WATR records → water material blocks (colours, fresnel, normal textures), as E requested.

## Recommended next task
Capture 3 PC Skyrim LE reference shots (riverwood_centre, whiterun_approach, mountain_west at 12:00, matching
weather, fov 65, `getpos` logged), diff them with img-diff against osk-view, and calibrate the two biggest unknowns:
the exposure / grade pivot and the terrain UV scale. In parallel, B1 handles converter requests 1, 2 and 5 (effect
falloff, refraction flag, objects atlas size), which fix the largest remaining artefacts.
