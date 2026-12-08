# E3: Vita GXM rendering, wave 3 (2026-12-08)

Branch `t3/vita-gxm-rendering`, rebased on main bb06b42 (B5 contract v1.3 and F3 included).
All Vita numbers below come from **Vita3K (EMULATOR)**. Draw, program, texture and UB counters are exact.
Milliseconds are emulator CPU time and say nothing about hardware. GPU time is not measurable in Vita3K.

## What changed

| Area | Change | Files |
|---|---|---|
| Effects | **Root cause of the black FX shapes:** `build_material_block` set EMIT (the effect base colour that `effect_v` multiplies by) only for `OSK_MAT_GLOW`, so every BSEffectShader got colour 0. Effects now use `emissive.rgb * mult` (or `* 1` when mult is 0). | gfx_resource.c |
| Effects | Every NiAlphaProperty src/dst pair maps exactly onto GXM factors (`GFX_BLEND_NI`). The common pairs keep the shared ids, so no extra programs are created for them. | gfx_internal.h, gfx_program.c |
| Effects | `effect_at_f` (alpha-tested effects without blending, opaque pass). `effect_v` computes the view-angle falloff from material EXTRA0. Gfx fills EXTRA0 from `OSK_MAT_EFFECT_FALLOFF` / `specular[0..3]` (contract v1.3) and leaves it disabled otherwise. | effect_v.cg, inc_effect_frag.cg, effect_at_f.cg |
| Skips | Refraction-only shapes (`OSK_MAT_REFRACTION`, with diffuse == normal as the pre-v1.3 fallback) and BSSkyShader shapes are skipped and counted. The osk-view-style effect heuristics were removed because B5 now drops editor markers and emitter sources. | gfx_resource.c |
| Translucent | The producer already keys OSK_PASS_TRANSLUCENT back to front. Gfx keeps those keys untouched (see State sort). | gfx_submit.c |
| Sky | Built-in dome (gfx_sky.c, 726 verts / 1344 tris). Vertex colours carry the analytic weights of `tools/oskview/shade.h sh_sky_weights`, with rings placed densely at the curve knees. It is drawn once at the start of OSK_PASS_SKY, after every opaque pass, at z = w (far plane), with LESS_EQUAL and no depth write. New frame slot `OSK_F_SUN_DISC_DIR` (34) takes `OskFrameView.sun_disc_dir`. Disc maths moved to float, because the 0.9997..0.99996 cosine thresholds are finer than half precision's step at 1.0. Disc constants now match osk-view. Clouds: `osk_gfx_set_sky_textures(c0, c1)` switches to `skycloud_v/f`, but nothing calls it yet (see requests). | gfx_sky.c, gfx_submit.c, inc_sky_*.cg, shader_abi.h, gfx.h |
| Point lights | `OskFrameView.point_lights[4]` feed `OSK_F_POINT_LIGHT` (camera-relative position, w = 1/radius). Each submesh gets a `program_pl` variant: lit→lit_pl4, foliage→foliage_pl4, litnm/litnm_spec→litnm_pl2, lit_skin→lit_skin_pl4, litnm_skin→litnm_skin_pl2. It is selected per frame only when `point_light_count > 0`, so exteriors keep the cheap programs. | gfx_resource.c, gfx_submit.c |
| Skinned | Layout OSK_VF_SKINNED gains `aBones` (u8, not normalised, @24). New programs `lit_skin_v`, `lit_skin_pl4_v`, `litnm_skin_v`, `litnm_skin_pl2_v` use an `OSK_SKIN` option in the shared includes (blend 4 rows, then transform position, normal and tangent). `uBones[192]` sits in the vertex default buffer and gfx copies `bone_count*12` floats from `OskDrawItem.bones`. Without a palette, identity rows give the bind pose. Palette sizes come from `OskSkinHeader` / `OskSkinSubmesh.palette_count`. | inc_common.cg, inc_lit_vert.cg, inc_litnm_vert.cg, gfx_program.c, gfx_resource.c, gfx_submit.c |
| Terrain | Layer UV is now 24 repeats per cell side, relative to the cell origin (TERRAIN_UV.md, same as osk-view). It was 8 (512 units per repeat). | gfx_resource.c |
| Foliage | `OSK_MAT_SOFT_LIGHT` passes `param_h[0]` (LightingEffect1) to `OSK_M_PARAMS.z`. Before, the wrap was 0 on Vita while osk-view assumed 0.5. | gfx_resource.c |
| State sort | Opaque, terrain and alpha-test passes are re-keyed as pass, program, diffuse texture, mesh (material-block group), with producer depth as the tie-break. SGX is a TBDR, so HSR makes opaque order irrelevant for overdraw. Sky, water and translucent keep the producer keys. `OSK_GFX_F_WORLD_ORDER`, or the file `ux0:data/opensk/gfx_world_order`, restores producer order for A/B tests. | gfx_submit.c, gfx_gxm.c, gfx.h |
| Stats | `osk_gfx_extra_stats()`: skipped submeshes, sky, skinned and translucent draws, point lights, UB rebinds. Gfx logs one stats line every 300 frames. | gfx.h, gfx_submit.c, gfx_gxm.c |
| HUD | The GPU line was ~100 columns (78 fit at 12 px/glyph). It is now split into two lines with the extra stats. | engine/app/vita/main_vita.c |
| Bench | bench/gxm/skin.c builds a 3-bone tube as a real OSKM + OskSkinHeader payload and loads it through the OskGpuApi zero-copy path. New verification scene `skin` / `skin_pl` (6 bending tubes, 2 coloured point lights). run_vita3k.sh window-captures them in QUICK mode. | bench/gxm/* |

## Captures (not committed; `/Users/jwalr/OpenSK-Vita-data/captures/e3/`)
- `before_vita3k_riverwood.png`: opaque black FX shapes (sign ring, bird-flock arrow), clear-colour sky, HUD overflow.
- `after_vita3k_riverwood.png`: no black shapes, sky dome, translucent waterfall, HUD fits.
- `after_vita3k_riverwood_turned_actors.png`: local test build turned 180° (not committed). 39 skinned draws ran and F3 reports 2 actors visible, but the guards cannot be picked out in the frame (see issues).
- `bench_skin.png`, `bench_skin_pointlights.png`: Vita3K, skinning bends correctly. The point lights tint the per-vertex-lit tubes, and the normal-mapped tubes at the time of capture (before `litnm_skin_pl2_v` existed) did not.
- `ref_spawn_h12.png`: osk-view at the spawn pose (SkyrimCloudy 12:00).

## Measurements (Vita3K = EMULATOR; Riverwood spawn 21600,-45600, heading 0.35, frame 1200, same build)

| run | draws | tris | program changes | texture changes | UB binds | translucent | submit ms (EMULATOR) |
|---|---|---|---|---|---|---|---|
| producer order (`gfx_world_order`) | 1083 | 601656 | 41 | 1024 | 627 | 50 | 2.09 |
| gfx state sort (default) | 1083 | 601656 | **24** | **761** | 627 | 50 | 3.81 (other samples 1.92 / 3.52 / 3.10) |

Texture changes count every unit bind (terrain binds 5). UB rebinds don't drop because every submesh owns its own
128 B material block. Deduplicating identical blocks is the next lever. The emulator ms values are noisy and don't
show the cost of the extra radix passes (the re-keyed keys vary in more bytes). That cost needs hardware timing.

## Shader cost notes (psp2cgc static, see SHADER_STATS.md)
- effect_v 26 → 39 USSE instr (falloff). effect_at_f 11. sky_f 23 → 24 (float disc), sky_v unchanged.
- lit_skin_v 87 (lit_v 37), litnm_skin_v 107 (litnm_v 51), lit_skin_pl4_v 155, litnm_skin_pl2_v 158.
  Default buffer is 780 words, 3120 B per draw worst case.
- Header field 0x34 reads 48 for lit_skin_v / litnm_skin_v and 8 for the larger skinned PL variants. Its meaning
  for dynamically indexed default-buffer arrays is unverified (SHADER_STATS.md).

## Systematic osk-view vs Vita differences (frame constants, SkyrimCloudy 12:00, Riverwood)
Vita values come from engine/env through a scratch host program (`osk_env_evaluate` + `apply_frame_view`).
osk-view values come from weather.h / shade.h. Gfx consumes the frame view as given; none of these are gfx bugs.
1. **Ambient axis sign.** engine/env treats DALC colours as stored under the opposite axis (`(X− − X+)/2`).
   osk-view `set_dalc` uses `(X+ − X−)/2`, so its directional term has the opposite sign (env amb z column
   +0.20/+0.19/+0.18). env's reading is the physical one: SkyrimClearFF z− (191,214,221) is the brighter colour,
   and under env's mapping it lights up-facing surfaces. **Recommend flipping osk-view's set_dalc** (E2 issue #7).
2. **Sun intensity.** osk-view multiplies the sun by the IMGS sunlight scale (2.70 here, `hdr_scale` on by
   default). env does not (sun 0.694, 0.608, 0.588). Lead decision: without a tonemapper, ×2.7 blows out.
3. **Grade contrast pivot.** osk-view uses 0.5. env uses 0.35·(luma(amb) + 0.35·luma(sun)) = 0.269 here, so the
   offset is −0.081 vs −0.15. Same sat/bright/contrast (1.18 / 1.12 / 1.30).
4. Sky colours and weights now match by construction (same rows, same weight curve, same disc constants).
5. Fog: both give 0..100000, power 0.40, max 0.88 for this weather.

An exact image diff (img-diff) was **not** done: with the app's spawn pose (feet −14 + eye 118, yaw 20.05°,
fov 65 at 4:3) osk-view does not reproduce the Vita framing, and moving back 300 or 600 units does not either.
The app has no deterministic camera-pose or HUD-off capture mode. Request below.

## Remaining issues
- Skinned actors (F3): 39 skinned draws ran with no gfx errors, but the guards are not identifiable in the turned
  capture. They may be occluded, or the palette space (skin → object, inverse bind applied) may disagree. The gfx
  path is verified with synthetic palettes in bench/gxm. F3 should check with a clear view.
- Clouds: no texture binding yet (`osk_gfx_set_sky_textures` is not called). meshes/sky/clouds.nif layers are skipped.
- Not implemented: soft effects (needs a depth read), effect lighting, greyscale palette, rim light, refraction pass.
- `sceGxmTextureSetU/VAddrMode returned UNSUPPORTED` in Vita3K (pre-existing: REPEAT on a linear NPOT texture).
- The Vita3K "write protected region" access-violation lines also appear in earlier runs (4 per run). They are not new.
- Vita3K window shots can capture a foreign emulator window (the hwsim fork runs outside the lock and its window
  also matches "Vita3K"). Check captures before trusting them.

## Interface change requests
1. engine/app (lead): call `osk_gfx_set_sky_textures()` with the current weather's cloud layer textures
   (env: `clouds[k]` texture keys via the residency manager).
2. engine/app (lead): a capture mode, for example `ux0:data/opensk/capture.txt` = x y z yaw pitch hour weather,
   HUD off, so Vita3K frames can be diffed with osk-view pixel for pixel.
3. tools/oskview (E2): flip `set_dalc` to env's axis convention, or document why not. Decide on sun ×IMGS scale
   and the contrast pivot together with engine/env.
4. No change to engine/common/draw.h was needed.
