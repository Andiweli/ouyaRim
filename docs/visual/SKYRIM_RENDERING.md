# Skyrim LE rendering model → Vita shading plan

Owner: Agent E. Status: v1 (2026-12-08). Scope: what Skyrim LE (2011, D3D9 SM3) computes per pixel /
per vertex, from evidence, and what OpenSK-Vita does instead on the SGX543MP4+.

## 0. Evidence and how it was obtained

| Tag | Source | What it gives |
|---|---|---|
| **[BSA]** | `Skyrim - Shaders.bsa` (LE, v104, 122 files) unpacked with a throw-away BSA reader into the session scratchpad (never committed). Contains `shadersfx/lighting/059/p<hex>.fxp` (120 lighting technique files × 40 pixel-shader variants = 4332 PS), `shadersfx/shaders001.fxp` (468: effect, water, grass, particles, utility, shadow) and `shadersfx/imagespace002.fxp` (60). | D3D9 bytecode with **CTAB constant tables** (names of every uniform/sampler) |
| **[RT]** | `~/Skyrim-Vita/local/shaders/*.bin`: 476 shaders the earlier recompiler project captured from the running game (incl. the lighting/sky/LOD **vertex** shaders, which are not in the BSA) | same, vertex side |
| **[DIS]** | All of the above disassembled with `~/Skyrim-Vita/build/dev/tools/shaderinfo --dis` (the user's SM3 parser, `src/gfx/sm3.cpp`) | instruction-level maths; quoted below as "PS 0x401" etc. |
| **[UESP]** | UESP Skyrim Mod:Mod File Format pages for WTHR, IMGS, IMAD, CELL (XCLL), LTMP, LAND (field names; quoted from memory of those pages, not re-fetched in this session — verify field order against UESP before the converter relies on it) | which record fields feed which shader constant |
| **[INF]** | Inference (marked). Treat as hypothesis to validate with VALIDATION.md captures. |

### 0.1 Lighting technique numbering (empirical, from [BSA] CTABs)

The file name is the technique descriptor. By diffing each file's constant set against `p1`:

| bit / field | evidence (extra constants vs `p1`) | meaning |
|---|---|---|
| `0x1` | present in every file | vertex colours on [INF] |
| `0x2`, `0x4` | `p5`, `p7` add `SpecularSampler`, drop the TBN | skinned, model-space normals (`_msn` + `_s` map) |
| `0x400` | `SpecularColor` | specular |
| `0x800` | `LightingEffectParams`, `SubSurfaceSampler` | soft lighting (wrap) |
| `0x1000` | `LightingEffectParams`, `SubSurfaceSampler` (rim mask) | rim lighting |
| `0x2000` | `BackLightMaskSampler` | back lighting |
| `0x10000` | `ProjectedNoiseSampler`, `ProjectedUVParams[2]` | projected UV (snow/moss overlay) |
| `0x80000` | `WorldMapOverlay*` | world-map overlay |
| `technique << 21` | 1 `EnvSampler`/`EnvMaskSampler`, 2 `GlowSampler`, 3 `HeightSampler` (parallax), 4 `Facegen0/1`, 5/6 `TintColor` (facegen tint, hair), 8 `MultiTextureDiffuse0..5`+`Normal0..5` (MTLand), 9 LODLand, 11 `MultiLayerParallax*`, 12 TreeAnim, 13 LODObj, 14 `Sparkle*`, 15 LODObjHD, 16 eye (env), 18 `LODNoiseSampler` (LODLandNoise), 19 `MultiTextureDiffuseLODSampler`+`LODTexParams` (MTLand-LOD blend) | technique id |

The ids 1–19 match the technique enumeration community SE tools use (e.g. Community Shaders'
`Lighting.hlsl`) [INF]. The 40 variants inside a file are 4 point-light-count groups × 10
shadow-mask configurations (instruction counts 31 / 55 / 77 / 99 for 0 → max point lights; variants
≥ 4 add `ShadowMaskSampler`, `VPOSOffset`, `ShadowLightMaskSelect`) [DIS].

## 1. Lighting equation (BSLightingShader)

From PS 0x1 variant 0 (31 instructions) [DIS], literally:

```
d      = tex2D(Diffuse, uv);                      alpha = d.a * MaterialData.z * vc.a
n      = normalize(TBN * (2*tex2D(Normal, uv).xyz - 1))
light  = DirectionalAmbient(3x4) * float4(n,1)    // 6-axis ambient as a linear 3x4 [INF on origin]
       + EmitColor
       + DirLightColor * saturate(dot(n, DirLightDirection))
       [+ sum_i PointLightColor_i * saturate(dot(n, L_i)) * (1 - saturate(d_i / r_i)^2)]   // variants 1-3
colour = d.rgb * light * vc.rgb
colour = lerp(colour, fog.rgb, fog.a)             // fog colour+factor come from the vertex shader
out    = colour * FogColor.w                      // FogColor.w: a global scalar, semantics unknown
```

Feature terms (each its own technique bit), all added to `light` before `* diffuse * vc`:

* **Specular (0x400)**: `H = normalize(normalize(V) + L)`; `spec = pow(sat(n·H), SpecularColor.w)
  * DirLightColor * normalMap.a * MaterialData.y * SpecularColor.rgb`, added **after** the
  diffuse multiply (not tinted by vertex colour). Normal-map alpha is the specular mask.
* **Soft lighting (0x800)**: `w = LightingEffectParams.x; s = sat((N·L + w)/(1 + w));
  soft = (smoothstep(s) - smoothstep(sat(N·L))) * DirLightColor * SubSurfaceTex`.
* **Rim (0x1000)**: `rim = sat(V·-L) * pow(1 - sat(N·V), LightingEffectParams.y) * DirLightColor
  * SubSurfaceTex`.
* **Back light (0x2000)**: `sat(-N·L) * DirLightColor * BackLightMaskTex`.
* **Glow (technique 2)**: `light = EmitColor * GlowTex + ambient + sun` (glow scales emissive).
* **Env map (technique 1)**: cube fetch at `reflect`, `* EnvMask * EnvmapData scale * light`,
  added to the lit colour.
* **Vertex colour** multiplies the diffuse lighting (AO / tint baked by artists); for TreeAnim and
  LOD objects the vertex **alpha** is not opacity (tree: sway weight).
* **Shadows**: a screen-space shadow mask texture (`ShadowMaskSampler`, `VPOSOffset`) multiplies
  the sun term in variants ≥ 4; produced by the cascaded shadow pass (`SplitDistances`,
  `ShadowMapProj` in shaders001) [DIS].

Lighting is evaluated in whatever space the CPU supplies `DirLightDirection` in; the TBN rows come
from the VS. The ambient/directional colours per frame come from the current weather (exteriors)
or the cell's XCLL / lighting template LTMP (interiors) [UESP].

## 2. Fog

From every lit vertex shader [RT/DIS] (e.g. the 24-instruction static VS):

```
len   = length((WorldViewProj * p).xyz)            // clip-space xyz length, not view distance
f     = saturate(len * FogParam.y - FogParam.x)    // x = near/(far-near), y = 1/(far-near)
f     = min(pow(f, FogParam.z), FogParam.w)        // z = power, w = max
fog   = float4(lerp(FogNearColor, FogFarColor, f), f)    → varying, applied per pixel as lerp
```

WTHR provides per time-of-day fog near/far distance, power, max (FNAM: day near, day far, night
near, night far, day power, night power, day max, night max) and fog near/far colours (NAM0 colour
table) [UESP]; interiors use XCLL fog near/far colour, near/far distance, power, max [UESP]. No
height fog in the LE shaders (no world-Z term in any fog computation) [DIS].

## 3. Sky

* **Dome** (VS with `BlendColor[3]`, `VParams`) [RT]: per-vertex colour =
  `(BlendColor0*vc.r + BlendColor1*vc.g + BlendColor2*vc.b) * VParams.x`; position written as
  `(x, y, w, w)` → far plane. The dome mesh's vertex colours are the blend weights. Which WTHR
  colours feed BlendColor0..2 is not visible in the shader [INF: sky-upper / horizon / sky-lower].
* **Sun / moons / stars / clouds** are separate meshes with simple textured shaders (a second sky
  VS has `World`, `EyePosition` and fades by `saturate((z - eye.z)/17)`) [RT]. WTHR supplies up to
  4 cloud layers (textures, per-ToD colours and alphas, scroll speeds) [UESP].
* 17 per-time-of-day colours per WTHR (sky upper, fog near, ambient, sunlight, sun, stars, sky
  lower, horizon, effect lighting, cloud LOD diffuse/ambient, fog far, sky statics, water
  multiplier, sun glare, moon glare) at 4 key times (sunrise, day, sunset, night) [UESP]; the game
  interpolates between key times and between outgoing/incoming weather during transitions [INF].

## 4. Terrain and LOD

* **Near terrain, MTLand (technique 8)** [DIS PS 0x1000001, 69 instr]: 6 layers, each with
  diffuse **and** normal map (12 samplers), weights per vertex (`v4.xyzw`, `v5.xy`), base weight
  `1 - sum(others)` computed in the VS; normals and diffuses blended linearly, tangent-space normal
  → TBN; lit like BSLightingShader; vertex colour multiplies; alpha output 0.
* **Near→LOD texture blend, MTLandLODBlend (technique 19)** [RT VS with `LandBlendParams`]: blend
  factor `1 - saturate((9625.6 - dist_xy(p, LandBlendParams.zw)) / 2662.4)`, i.e. the near terrain
  fades to the LOD terrain texture between 6963 and 9626 units (≈1.7–2.35 cells) from
  `LandBlendParams.zw` [INF: player position]; LOD texture uv = `uv*TexcoordOffset/96 + LandBlendParams.xy`.
* **LOD land, LODLand (technique 9)** [DIS PS 0x1200005, 25 instr]: diffuse * (ambient + sun·n) * vc
  with a **model-space normal map** read as `n = 2*(tex.xzy - 0.5)` (no TBN). Distant mountain shape
  comes almost entirely from this normal map (the .btr meshes are coarse). The diffuse is also multiplied by
  `0.8333 * LODNoise + 0.37` (LODLandNoise, the variant the game uses): the texture's mean is 0.213, so **x 0.5475 on average**.
* **LOD objects (13/15)** [DIS 0x1A00001, 30 instr]: standard **tangent-space** lit (only the .btr maps are model-space).
* **LOD snow**: .bto shapes named `objsnow` / `objsnowHD` (level 4 only) are drawn with SnowLODMaterial / SnowLODMaterialHD.
  Per pixel: the snow colour replaces the diffuse where `n.z * va - cos(angle) > k * noise` (plain: 100 deg, k 0.25; HD:
  `n.z - cos(87 deg) + 2.5 (va - 0.5) > 0.45 * noise`, so the HD shapes' vertex alpha matters). Details: `osk/lodsnow.h`.
* **Tree LOD light** [measured, 2026-12-10: the billboard atlas replaced by grey and by black in the real game, the
  difference gives the light]: (1.20, 1.22, 1.19) at 12 h in clear weather = `NAM0 Ambient + 0.85 * sun.z * NAM0 Sunlight`
  (rms 0.74 / 255). No directional ambient and no HDR sunlight scale. The factor that fits is 0.81 / 0.86 / 1.05 at 12 / 9 /
  17 h; 7 h fits poorly.
* Terrain texture tiling scale: **24 repeats per cell side (12 per quadrant)**, medium confidence, from the
  MTLandLODBlend `uv/96` relation + level-4 LOD textures + eye-height scale (E2, TERRAIN_UV.md); confirm on a PC capture.

## 5. Trees and grass

* **TreeAnim (technique 12)** [RT VS with `TreeParams`, 29 instr]: `t = TreeParams.x*y*w`;
  `phase = obj.x + obj.y + obj.z`; two waves `frac(t*{0.1, 0.25} + phase + 0.5)*2-1` → smoothstep
  of `|x|` (smoothed triangle wave); `sway = w0 + 0.1*w1`; `p += normal * sway * TreeParams.z *
  vc.a`. The PS is the standard lit one (vertex alpha not opacity).
* **Grass** (shaders001 VS 06, 67 instr) [DIS]: instanced; wind `sin(((inst.x+inst.y)/128 +
  WindVector.w) * 2π) * WindVector.z * vc.a²` along `WindVector.xy`; **lit per vertex** using the
  instance's up axis as the normal (`DirLightColor * sat(L·up) * vc * AdditionalParam.x +
  AmbientColor * vc`), distance alpha fade `1 - sat((d - AlphaParam.z)/AlphaParam.w)`, fog.

## 6. Water

Shaders001 has 10 water PS (50–132 instr): reflection + refraction + depth + 3 normal layers +
displacement for the full version; the simplest (49 instr, `DeepColor ShallowColor ReflectionColor
FresnelRI NormalsAmplitude SunDir SunColor VarAmounts WaterParams`) [DIS]:
`n = lerp(up, normalTex, NormalsAmplitude.x)`, `F = lerp(FresnelRI.x, 1, (1 - n·V)^5)`, sun
specular `pow(sat(R·L), VarAmounts.x) * SunColor * SunDir.w`, shallow/deep colour lit by `sat(L·n)`,
reflection colour `ReflectionColor * VarAmounts.y` mixed by F, fog lerp, alpha 1. Water VS has its
own fog constants (`VSFogParam`) and scrolling (`NormalsScroll0/1`) [RT]. WATR records give the
colours/fresnel/scroll speeds [UESP].

## 7. Effects

BSEffectShader PS (shaders001 effect family, 7–49 instr) [DIS]: `base * BaseColor * vc`, optional
greyscale palette (`GrayscaleSampler`, dependent read on base alpha), `LightingInfluence` lerp
towards lit colour, soft-particle depth fade (`DepthSampler`, `CameraData`), membrane rim
(`MembraneRimColor`), point lights for lit particles (`PLight*`), fog lerp.

## 8. Imagespace

HDR tonemap PS (`imagespace002` #15, 37 instr) [DIS], exact:

```
scene = Blend * ColorRange.y;   bloom = Image * ColorRange.y;   (Avg.x, Avg.y) = adapted/target lum
L     = luma(scene) * Avg.y/Avg.x                          // key scaling (eye adaptation)
Ld    = L * (1 + L / Param.y) / (1 + L)                    // Reinhard with white point (Param.y = white²)
c     = scene * Ld/luma(scene) + bloom * saturate(Param.x - Ld)
g     = luma(c)                                             // Rec.709 weights 0.2125 0.7154 0.0721
c     = lerp(g, c, Cinematic.x)                             // saturation
c     = lerp(c, g * Tint.rgb, Tint.w)                       // tint
c     = lerp(avg, c * Cinematic.w, Cinematic.z)             // brightness, contrast around Avg.x
c     = lerp(c, Fade.rgb, Fade.w)                           // IMAD fade
```

Bloom: bright-pass + separable blurs (`BlurOffsets`, `BlurBrightPass`, `AvgLum`) [DIS]; eye
adaptation `Adapt` pass [RT] moves both Avg channels towards the same blurred scene luminance at two rates, so
Avg.y/Avg.x = 1 once the scene is steady (T-LIGHT, docs/env/LIGHTING.md): the tonemap is then ≈ identity for
IMGS white ≈ 1, and the contrast pivot is the adapted scene luminance. Fields map to IMGS (HDR: eye adapt speed/strength, bloom blur
radius, bloom threshold/scale, receive bloom threshold, white, sunlight scale, sky scale;
Cinematic: saturation, brightness, contrast; Tint colour + amount) and IMAD (animated modifiers
of the same, fade colour) [UESP]. Others present: DOF, radial blur, double vision, water
displacement, refraction [DIS names].

---

# Vita plan (per feature)

Targets: 960×544, 30 fps on a 222 MHz SGX543MP4+. Principles: per-vertex wherever Skyrim's term is
low-frequency; half precision for colours/lighting; float for UVs and positions; non-dependent
texture reads only; no dynamic branching in fragment programs (permutations instead); one 48-byte
per-draw upload. Program list, pairings and stats: `engine/shaders/shader_abi.h`, SHADER_STATS.md.

## Tiers

| tier | where | programs | per pixel | per vertex |
|---|---|---|---|---|
| hero/near | refs within the near radius (initially 1 cell; tune by measurement) with a normal map | `litnm_v/f`, `litnm_spec_v/f` (specular materials), `litnm_pl2_v/f` (interiors) | 2 fetches, n·L, [spec], [2 point lights], fog, grade (17 / 23 / 37 instr) | TBN rotation of L/H/light vectors, ambient |
| mid | everything else loaded | `lit_v`/`lit_pl4_v` + `lit_f` (`lit_at_f` alpha-tested) | 1 fetch, 7 instr | full Skyrim light sum (+4 point lights) |
| foliage | trees/shrubs (TreeAnim, alpha-tested) | `foliage_v`/`foliage_pl4_v` + `lit_at_f` | 1 fetch + discard, 11 instr | sway, light, soft wrap |
| terrain | loaded LAND quadrants | `terrain_v/f` | 5 fetches, 17 instr | light, weights |
| far | .btr / .bto LOD | `lodmsn_v/f` (land), `lodsnowpx_v/f` (snowy objects), `lod_v` + `lit_f`/`lit_at_f` (other objects), `treelod_v` | 2 / 1 fetches | light |
| sky | dome | `skycloud_v/f` (`sky_v/f` when clear) | 0–2 fetches | gradient |

## Feature table

| Skyrim feature | Vita implementation | baked by converter | dropped / approximated (least-noticeable substitute) |
|---|---|---|---|
| Directional ambient (3x4) | exact maths, per vertex (`osk_ambient`) | — | per-pixel normal not used for ambient in `litnm` (ambient is low frequency) |
| Sun N·L | per pixel (near, tangent-space L) / per vertex (mid, foliage, terrain) | — | mid tier loses normal-map detail beyond the near radius |
| Emissive | exact (`EMIT` in material block) | material emissive*mult | glow maps (technique 2) not sampled yet → add `lit_glow` permutation (1 extra non-dep fetch) when glowing windows matter |
| Specular | near tier only, Blinn-Phong as Skyrim, normal-map alpha mask | spec colour × strength, gloss | half vector per vertex (renormalised per pixel); none in mid/far |
| Soft / rim / back light | soft wrap per vertex in foliage (subsurface map → white) | wrap from LightingEffectParams | rim & backlight dropped (subtle, mostly characters) |
| Point lights | 4 per vertex (`*_pl4_v`); 2 per pixel + 2 per vertex in `litnm_pl2` | — | CPU picks the 4 most important lights per frame (nearest/brightest to camera); per-draw light selection is a later optimisation |
| Shadows | none in v1 | — | sun shadows dropped; vertex colour AO + blob shadows (`blob_f`) under actors; later: baked sun-visibility per vertex for statics (converter) |
| Vertex colours | exact | as authored | — |
| Fog | exact Skyrim formula per vertex incl. clip-length distance, power and max | — | — (needs `fog_far_color`, power, max in OskFrameView, see requests) |
| Sky dome | exact per-vertex BlendColor model with the converted Skyrim dome mesh | dome mesh + vertex colours | — |
| Sun / moons / stars | the climate's sun and glare pictures as sky quads (gfx_sky.c `quad_draw`); moons/stars additive `skylayer_f` / `skymoon_f` draws after the dome (gfx_sky.c, `stars.osk`) | sun/moon textures | glare over silhouettes |
| Clouds | 2 layers in the sky pass (projected per vertex) | cloud textures | WTHR's 4 layers → the 2 most opaque at the current ToD |
| Terrain | base + 4 layers diffuse, per-vertex light | 4 strongest layers + renormalised weights (D-004) | per-layer normal maps dropped; 6→5 layers; MTLandLODBlend fade dropped (LOD terrain draws beyond the loaded grid, seam hidden by fog / LOD normal map) |
| LOD land | model-space normal map per pixel, exact swizzle; albedo x 0.5475, ambient follows the normal (T-LODLIGHT) | LOD textures + normal maps | LODNoise: its mean only |
| LOD objects | per-vertex lit, atlas; snow per pixel from the normal map (T-LODSNOW) | `lodsnow.osk` | normal map moves the snow, not the light; noise at its mean; texture top taken as uphill |
| LOD trees | one light for all (T-LODLIGHT), alpha test | atlas | — |
| Trees | exact Skyrim sway | — | — |
| Grass | (wave 2) per-vertex lit instanced quads; reuse `foliage_v` style | — | — |
| Water | 2 of 3 scrolled layers, depth from the vertex alpha, fresnel + distance reflection of the sky's colour, sun glints | WATR, weather water multiplier / sky / sun rows | refraction (the bed shows through the blend), cube map and displacement dropped; cell planes have no depth: opaque |
| Effects | unlit, fog-aware; additive fades in fog | — | greyscale palette, soft particles, membrane rim dropped |
| HDR / eye adaptation | **CPU** (T-LIGHT): sun × IMGS sunlight scale; tonemap ratio at the pivot and the pivot estimate folded into the grade; no HDR target | — | per-pixel Reinhard white (≤ ~4 %), bloom and adaptation transients dropped (docs/env/LIGHTING.md) |
| Cinematic grade + IMAD fade | **affine 3x4 colour matrix** per frame in every world fragment program (2–3 instr) | — | — (exact: saturation, tint, brightness, contrast and fade are all affine in colour) |
| Bloom | none in v1 | — | optional quarter-res bright-pass later if measurement allows |
| `FogColor.w` output scale | folded into the grade matrix | — | — |

### Colour grade matrix (CPU, per frame)

With `g(c) = w·c` (`w` = Rec.709 weights), saturation `s`, tint `(t, a)`, brightness `b`, contrast
`k` around average `m`, fade `(f, α)`:

```
c1 = s*c + (1-s)*g(c)                     // = S c,   S = s*I + (1-s)*1*w^T
c2 = (1-a)*c1 + a*t*g(c1)                 // = T c1,  T = (1-a)*I + a*t*w^T
c3 = k*b*c2 + (1-k)*m                     // brightness, contrast
c4 = (1-α)*c3 + α*f
M  = (1-α)*k*b * T*S ;  o = (1-α)*(1-k)*m + α*f      → uFrame[GRADE+r] = (M[r][0..2], o[r])
```

Applied after fog, before output (as Skyrim's imagespace runs after the scene). UI is not graded.

## Precision rules used

* positions, UVs, fog distance, sway phase: float. UV varyings are `float2` (a `half` UV loses
  sub-texel precision above uv≈2 on a 512² texture).
* lighting, colours, normals, fog colour/factor, tangent-space vectors: `half`.
* point-light vectors are pre-divided by the light radius in the VS so `dot(l,l)` stays ≤ ~1 in
  range (half max = 65504; Skyrim distances are in the thousands).
* texture fetches cast to `half4`.

## Interface change requests (for the lead)

1. `OskFrameView`: add `fog_far_color[3]`, `fog_power`, `fog_max` (Skyrim fog has near/far colours,
   power and max; today only one colour + near/far). Until then gfx sets near=far colour, power 1,
   max 1.
2. `OskFrameView`: add `ambient_dir[3][4]` (directional ambient) or the 6 DALC colours; today only
   one ambient colour (gfx then sets rows to (0,0,0,ambient)).
3. `OskFrameView`: add sky colours (3 blend colours, sun disc colour), up to 2 cloud layers
   (texture keys, colours, alpha, scroll), colour-grade parameters (or a ready 3x4 matrix), and up
   to 4 point lights.
4. Water/WATR parameters per water draw (material block) — needs a water material record in the
   world/cell format.
5. Terrain uv mapping per quadrant (EXTRA0/1 rows) — gfx can compute it at `terrain_create` from
   `OskTerrainHeader` once the tiling scale is measured.
