/* T-CHARS actor shading: the CPU side of the actor programs (header-only, host-testable; tests/gfx_test_actorshade.c).
 *
 * Contract: osk/mesh.h "[v1.6] actor shading" (material classes SKIN / HAIR / FACEGEN, tint bytes) and engine/common/draw.h
 * OskDrawItem.actor_tint (per-draw actor colour). Programs (engine/shaders, gfx_resource.c abi_pair):
 *   HAIR    lit_skin_hair_v(+_pl4) -> lit_at_f / lit_f      colour *= lerp(1, tint, vertex green)
 *   FACEGEN litnm_skin_msn_v(+_pl2) -> litnm_facegen_f(+_pl2) base = (c*c + 2*t*c*(1 - c)) * detail
 *   SKIN    litnm_skin_(msn_)tint_v(+_pl2) -> litnm_tint_f(+_pl2) base = c*c + 2*T*c*(1 - c), T = actor skin colour
 * T-CHARS2 (mesh.h [v1.8], Skyrim LE p800c07 / pa00c07 / p2000c01): with OSK_MAT_SUBSURFACE the FACEGEN / SKIN programs
 * are the *_ss_* twins (soft light through _sk, _s specular); EYE: litnm_skin_eye_v -> litnm_eye_f (cube map).
 * Formulas: Community Shaders reconstruction of Skyrim's BSLightingShader, package/Shaders/Lighting.hlsl
 * (GetFacegenBaseColor, GetFacegenRGBTintBaseColor, HAIR), cross-checked against the data: an NPC's FaceGen hair NIF tint
 * is exactly 2 * its HCLF colour / 255, and the facetint texture averages its QNAM skin colour (0.87 for NPC_ 00035533).
 * The osk_actorshade_ref_* functions are CPU references of the fragment maths (tests; osk-view parity later). */
#ifndef OSK_GFX_ACTORSHADE_H
#define OSK_GFX_ACTORSHADE_H

#include <osk/mesh.h>
#include <osk/types.h>

#include "shaders/shader_abi.h"

/* T-CHARS2 (mesh.h [v1.8]) A/B switches, g_gfx_actorshade_flags (Vita: gfx_resource.c gfx_actorshade_init). */
#define OSK_GFX_ACTORSHADE_NO_SS 1u  /* skin without soft light / specular (T-CHARS programs) */
#define OSK_GFX_ACTORSHADE_NO_EYE 2u /* eyes without the cube map */
extern u32 g_gfx_actorshade_flags;

/* Does a SKIN / FACEGEN material carry the [v1.8] subsurface + specular texture? */
static inline int osk_actorshade_subsurface(const OskMaterial *m) {
    return (m->flags & OSK_MAT_SUBSURFACE) && m->env_mask_key &&
           (m->shader_class == OSK_SHADER_SKIN || m->shader_class == OSK_SHADER_FACEGEN);
}

/* Issue 4: an alpha-tested SKIN / FACEGEN material with a normal map (Khajiit heads: the fur fringe in the diffuse alpha,
 * alpha ref 73 / 82) draws with the alpha-tested twins of its actor programs (litnm_tint(_ss)_at(_pl2)_f,
 * litnm_facegen(_ss)_at(_pl2)_f). Before, the alpha test dropped it to the vertex-lit lit_skin_v, which has neither the
 * skin colour nor the facetint: a grey head on a tinted body that the skin tone slider did not change. */
static inline int osk_actorshade_alpha_twin(const OskMaterial *m) {
    return (m->flags & OSK_MAT_ALPHA_TEST) && (m->flags & OSK_MAT_NORMAL_MAP) && !(m->flags & OSK_MAT_EFFECT) &&
           (m->shader_class == OSK_SHADER_SKIN || m->shader_class == OSK_SHADER_FACEGEN);
}

/* Material block EXTRA0 for the actor classes (shader_abi.h OSK_M_EXTRA0; other classes untouched, returns 0).
 *   HAIR    EXTRA0 = (NIF hair tint rgb, 0)                       (lit_skin_hair_v)
 *   FACEGEN EXTRA0 = (1 when a detail map is bound else 0, 0, 0, 0) (litnm_facegen_f) */
static inline int osk_actorshade_block(f32 extra0[4], const OskMaterial *m) {
    if (m->flags & OSK_MAT_EFFECT) return 0;
    if (m->shader_class == OSK_SHADER_HAIR) {
        osk_material_tint(m, extra0);
        extra0[3] = 0.0f;
        return 1;
    }
    if (m->shader_class == OSK_SHADER_FACEGEN) {
        extra0[0] = m->env_key ? 1.0f : 0.0f;
        extra0[1] = extra0[2] = extra0[3] = 0.0f;
        return 1;
    }
    if (m->shader_class == OSK_SHADER_EYE) { /* [v1.8] litnm_eye_f: env scale, 1 = mask from the env mask texture */
        extra0[0] = m->env_scale;
        extra0[1] = m->env_mask_key ? 1.0f : 0.0f;
        extra0[2] = extra0[3] = 0.0f;
        return 1;
    }
    return 0;
}

/* Per-draw uTint (vertex default uniform) from OskDrawItem.actor_tint: rgb * scale / 255, w = 1; zero when unset. */
static inline void osk_actorshade_tint_uniform(f32 out[4], const u8 actor_tint[4]) {
    if (actor_tint[3]) {
        const f32 k = (f32)actor_tint[3] * (1.0f / 255.0f);
        out[0] = actor_tint[0] * k;
        out[1] = actor_tint[1] * k;
        out[2] = actor_tint[2] * k;
        out[3] = 1.0f;
    } else {
        out[0] = out[1] = out[2] = out[3] = 0.0f;
    }
}

/* The same bytes for a piece that fades (gfx_submit.c, what metals mirror): uTint = as much of it as is there, 0 to 1. */
static inline void osk_actorshade_fade(u8 actor_tint[4], u32 full) {
    actor_tint[0] = actor_tint[1] = actor_tint[2] = (u8)full;
    actor_tint[3] = full < 255u ? 1u : 0u; /* (a scale, not a strength: with 255 here the wheel of Half Moon Mill was white from 2700 to 3000 units) */
}

/* Does a HAIR material carry v1.6 tint bytes? (older paks: 0,0,0 -> keep the vertex-colour multiply program) */
static inline int osk_actorshade_hair_tinted(const OskMaterial *m) {
    return m->shader_class == OSK_SHADER_HAIR && (m->effect_lighting | m->sky_object | m->sky_layer) != 0;
}

/* ---- CPU references of the fragment maths (one channel) ---- */
static inline f32 osk_actorshade_ref_rgb_tint(f32 c, f32 t) { return c * c + 2.0f * t * c * (1.0f - c); }
static inline f32 osk_actorshade_ref_detail(f32 detail_texel, int has_detail, int channel) {
    return has_detail ? 3.984375f * (detail_texel + (channel == 1 ? 0.0f : 0.00392156886f)) : 1.0f;
}
static inline f32 osk_actorshade_ref_facegen(f32 c, f32 facetint, f32 detail_texel, int has_detail, int channel) {
    return osk_actorshade_ref_rgb_tint(c, facetint) * osk_actorshade_ref_detail(detail_texel, has_detail, channel);
}
static inline f32 osk_actorshade_ref_hair(f32 tint, f32 vertex_green) { return 1.0f + (tint - 1.0f) * vertex_green; }
/* T-CHARS2: Skyrim soft-light multiplier, sat(smoothstep(sat((ndl + w) / (1 + w))) - smoothstep(sat(ndl))) */
static inline f32 osk_actorshade_ref_soft(f32 ndl, f32 wrap) {
    f32 s = (ndl + wrap) / (1.0f + wrap), c = ndl;
    s = s < 0.0f ? 0.0f : s > 1.0f ? 1.0f : s;
    c = c < 0.0f ? 0.0f : c > 1.0f ? 1.0f : c;
    f32 v = s * s * (3.0f - 2.0f * s) - c * c * (3.0f - 2.0f * c);
    return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
}

#endif
