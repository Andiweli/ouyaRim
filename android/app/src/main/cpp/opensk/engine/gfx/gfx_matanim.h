/* Material animation (T-FXANIM, osk/mesh.h v1.7 OskMatAnimTable): evaluates a material's tracks at a clock and patches
 * its E-ABI uniform block (shaders/shader_abi.h OskShMaterial). Header-only and platform-independent so the Vita
 * renderer (gfx_resource.c / gfx_submit.c), osk-sim's mock submit and the host test run the same code.
 *
 * The patch writes exactly the block slots the animated fields feed, with the same derivation as
 * gfx_resource.c build_material_block (keep the two in sync):
 *   UV_*            UV.xy = scale (0 -> 1), UV.zw = offset
 *   EMISSIVE_*      EMIT.rgb = colour * multiple (effects: always; lit: only with OSK_MAT_GLOW). A multiple the tracks do
 *                   not drive keeps the rest rule (effects: rest multiple <= 0 -> 1).
 *   ALPHA           EMIT.a = alpha (animated values are used as is, so a fade can reach 0)
 *   FALLOFF_*       EXTRA0 = (1 / (start - stop), -stop / (start - stop), start opacity, stop opacity) (effect + falloff)
 *   SPECULAR_*      SPEC.rgb (lit + OSK_MAT_SPECULAR), GLOSSINESS SPEC.a (<= 0 -> 1)
 *   ALPHA_TEST_REF  PARAMS.x = ref / 255 (OSK_MAT_ALPHA_TEST)
 */
#ifndef OSK_GFX_MATANIM_H
#define OSK_GFX_MATANIM_H

#include <math.h>
#include <string.h>

#include <osk/mesh.h>

#include "shaders/shader_abi.h"

/* Validated table of an OSKM payload (NULL when absent or malformed). `size` = payload bytes. */
static inline const OskMatAnimTable *osk_matanim_table(const OskMeshHeader *h, u32 size) {
    if (!(h->flags & OSK_MESH_F_MATANIM)) return NULL;
    u32 to = h->reserved[1];
    if ((to & 15u) || (u64)to + sizeof(OskMatAnimTable) > size) return NULL;
    const OskMatAnimTable *t = (const OskMatAnimTable *)((const u8 *)h + to);
    if (t->magic != OSK_MATANIM_MAGIC || t->version != OSK_MATANIM_VERSION) return NULL;
    u64 end = (u64)to + sizeof *t + (u64)t->material_count * sizeof(OskMatAnimMaterial) +
              (u64)t->track_count * sizeof(OskMatAnimTrack) + (u64)t->key_count * sizeof(OskMatAnimKey);
    if (end > size) return NULL;
    const OskMatAnimMaterial *m = (const OskMatAnimMaterial *)(t + 1);
    const OskMatAnimTrack *tr = (const OskMatAnimTrack *)(m + t->material_count);
    for (u32 i = 0; i < t->material_count; i++)
        if (m[i].material >= h->material_count || !m[i].track_count || m[i].track_count > OSK_MATANIM_MAX_STATE_TRACKS ||
            (u32)m[i].track_first + m[i].track_count > t->track_count)
            return NULL;
    for (u32 i = 0; i < t->track_count; i++)
        if (tr[i].target >= OSK_MATANIM_TARGET_COUNT || !tr[i].key_count || tr[i].key_count > OSK_MATANIM_MAX_KEYS ||
            (u32)tr[i].key_first + tr[i].key_count > t->key_count)
            return NULL;
    return t;
}
static inline const OskMatAnimMaterial *osk_matanim_materials(const OskMatAnimTable *t) {
    return (const OskMatAnimMaterial *)(t + 1);
}
static inline const OskMatAnimTrack *osk_matanim_tracks(const OskMatAnimTable *t) {
    return (const OskMatAnimTrack *)(osk_matanim_materials(t) + t->material_count);
}
static inline const OskMatAnimKey *osk_matanim_keys(const OskMatAnimTable *t) {
    return (const OskMatAnimKey *)(osk_matanim_tracks(t) + t->track_count);
}
/* Bytes of the tracks + keys arrays (what a renderer copies to CPU memory). */
static inline u32 osk_matanim_data_bytes(const OskMatAnimTable *t) {
    return (u32)t->track_count * (u32)sizeof(OskMatAnimTrack) + (u32)t->key_count * (u32)sizeof(OskMatAnimKey);
}
/* Entry for material `mat`, NULL when it is not animated. */
static inline const OskMatAnimMaterial *osk_matanim_find(const OskMatAnimTable *t, u32 mat) {
    if (!t) return NULL;
    const OskMatAnimMaterial *m = osk_matanim_materials(t);
    for (u32 i = 0; i < t->material_count; i++)
        if (m[i].material == mat) return &m[i];
    return NULL;
}

/* Controller-local time (NiTimeController cycle over [start, stop]). */
/* The most its tracks take the material's brightness (emissive[3]) to; 0 = they leave it. */
static inline f32 osk_matanim_peak(const OskMatAnimTable *t, const OskMatAnimMaterial *m) {
    const OskMatAnimTrack *tr = osk_matanim_tracks(t) + m->track_first;
    const OskMatAnimKey *k = osk_matanim_keys(t);
    f32 most = 0.0f;
    for (u32 i = 0; i < m->track_count; i++)
        for (u32 j = 0; tr[i].target == OSK_MATANIM_EMISSIVE_MULT && j < tr[i].key_count; j++)
            if (k[tr[i].key_first + j].value[0] > most) most = k[tr[i].key_first + j].value[0];
    return most;
}
static inline int osk_matanim_dim(const OskMatAnimTable *t, const OskMatAnimMaterial *m) { return osk_matanim_peak(t, m) <= 1.0f; }

static inline f32 osk_matanim_time(const OskMatAnimTrack *t, f32 clock) {
    f32 x = clock * t->frequency + t->phase, span = t->stop - t->start;
    if (t->cycle == OSK_MATANIM_CLAMP) return x < t->start ? t->start : (x > t->stop ? t->stop : x);
    if (!(span > 0.0f)) return t->start;
    if (t->cycle == OSK_MATANIM_REVERSE) {
        f32 u = fmodf(x - t->start, 2.0f * span);
        if (u < 0.0f) u += 2.0f * span;
        return t->start + (u < span ? u : 2.0f * span - u);
    }
    f32 u = fmodf(x - t->start, span);
    if (u < 0.0f) u += span;
    return t->start + u;
}

/* Piecewise-linear value of a track's keys (`keys` = the track's first key) at controller time lt. */
static inline void osk_matanim_value(const OskMatAnimTrack *t, const OskMatAnimKey *keys, f32 lt, f32 out[3]) {
    u32 n = t->key_count, i = 0;
    if (n <= 1 || lt <= keys[0].time) {
        osk_le32_copy(out, keys[0].value, 12);
        return;
    }
    if (lt >= keys[n - 1].time) {
        osk_le32_copy(out, keys[n - 1].value, 12);
        return;
    }
    while (i + 2 < n && keys[i + 1].time <= lt) i++; /* <= 32 keys: a linear scan beats a binary search here */
    const OskMatAnimKey *a = &keys[i], *b = &keys[i + 1];
    f32 dt = b->time - a->time;
    if (!(dt > 0.0f)) {
        osk_le32_copy(out, b->value, 12);
        return;
    }
    f32 u = (lt - a->time) / dt;
    for (int c = 0; c < 3; c++) out[c] = a->value[c] + (b->value[c] - a->value[c]) * u;
}

/* Animated material state: the fields tracks can drive, initialised from the rest material. */
typedef struct OskMatAnimState {
    f32 uv_offset[2], uv_scale[2];
    f32 emissive[4];   /* rgb, multiple */
    f32 alpha;
    f32 falloff[4];    /* effect: start cos, stop cos, start opacity, stop opacity */
    f32 specular[4];   /* lit: rgb * strength, glossiness */
    f32 alpha_ref;     /* 0..255 */
    u32 touched;       /* 1 << OSK_MATANIM_* of the targets written */
} OskMatAnimState;

static inline void osk_matanim_state_init(OskMatAnimState *s, const OskMaterial *m) {
    osk_le32_copy(s->uv_offset, m->uv_offset, 8);
    osk_le32_copy(s->uv_scale, m->uv_scale, 8);
    osk_le32_copy(s->emissive, m->emissive, 16);
    s->alpha = m->alpha;
    osk_le32_copy(s->falloff, m->specular, 16);
    osk_le32_copy(s->specular, m->specular, 16);
    s->alpha_ref = (f32)m->alpha_ref;
    s->touched = 0;
}

static inline void osk_matanim_set(OskMatAnimState *s, const OskMatAnimTrack *t, const f32 v[3]) {
    switch (t->target) {
    case OSK_MATANIM_UV_OFFSET_U: s->uv_offset[0] = v[0]; break;
    case OSK_MATANIM_UV_OFFSET_V: s->uv_offset[1] = v[0]; break;
    case OSK_MATANIM_UV_SCALE_U: s->uv_scale[0] = v[0]; break;
    case OSK_MATANIM_UV_SCALE_V: s->uv_scale[1] = v[0]; break;
    case OSK_MATANIM_EMISSIVE_MULT: s->emissive[3] = v[0]; break;
    case OSK_MATANIM_ALPHA: s->alpha = v[0]; break;
    case OSK_MATANIM_EMISSIVE_COLOR: memcpy(s->emissive, v, 12); break;
    case OSK_MATANIM_FALLOFF_START: s->falloff[0] = v[0]; break;
    case OSK_MATANIM_FALLOFF_STOP: s->falloff[1] = v[0]; break;
    case OSK_MATANIM_FALLOFF_START_OPACITY: s->falloff[2] = v[0]; break;
    case OSK_MATANIM_FALLOFF_STOP_OPACITY: s->falloff[3] = v[0]; break;
    case OSK_MATANIM_SPECULAR_COLOR:
        for (int c = 0; c < 3; c++) s->specular[c] = v[c] * t->aux[0];
        break;
    case OSK_MATANIM_SPECULAR_STRENGTH:
        for (int c = 0; c < 3; c++) s->specular[c] = t->aux[c] * v[0];
        break;
    case OSK_MATANIM_GLOSSINESS: s->specular[3] = v[0]; break;
    case OSK_MATANIM_ALPHA_TEST_REF: s->alpha_ref = v[0]; break;
    default: return;
    }
    s->touched |= 1u << t->target;
}

#define OSK_MATANIM_T(x) (1u << OSK_MATANIM_##x)

/* Writes the block slots fed by the touched fields (see the header comment). blk = OskShMaterial.v. */
static inline void osk_matanim_patch(f32 (*blk)[4], const OskMaterial *m, const OskMatAnimState *s) {
    const u32 t = s->touched;
    const int effect = (m->flags & OSK_MAT_EFFECT) || m->shader_class == OSK_SHADER_EFFECT;
    if (t & (OSK_MATANIM_T(UV_OFFSET_U) | OSK_MATANIM_T(UV_OFFSET_V) | OSK_MATANIM_T(UV_SCALE_U) | OSK_MATANIM_T(UV_SCALE_V))) {
        blk[OSK_M_UV][0] = s->uv_scale[0] != 0.0f ? s->uv_scale[0] : 1.0f;
        blk[OSK_M_UV][1] = s->uv_scale[1] != 0.0f ? s->uv_scale[1] : 1.0f;
        blk[OSK_M_UV][2] = s->uv_offset[0];
        blk[OSK_M_UV][3] = s->uv_offset[1];
    }
    if (t & (OSK_MATANIM_T(EMISSIVE_MULT) | OSK_MATANIM_T(EMISSIVE_COLOR))) {
        f32 mult = s->emissive[3];
        if (!(t & OSK_MATANIM_T(EMISSIVE_MULT)) && effect && !(mult > 0.0f)) mult = 1.0f; /* rest rule */
        if (mult < 0.0f) mult = 0.0f;
        for (int c = 0; c < 3; c++)
            blk[OSK_M_EMIT][c] = (effect || (m->flags & OSK_MAT_GLOW)) ? s->emissive[c] * mult : 0.0f;
        if (effect && (m->flags & OSK_MAT_PALETTE_COLOR)) blk[OSK_M_PARAMS][3] = mult > 1e-3f ? mult : 1e-3f; /* effect_pal*_f */
    }
    if (t & OSK_MATANIM_T(ALPHA)) blk[OSK_M_EMIT][3] = s->alpha > 0.0f ? s->alpha : 0.0f;
    if (effect && (m->flags & OSK_MAT_EFFECT_FALLOFF) &&
        (t & (OSK_MATANIM_T(FALLOFF_START) | OSK_MATANIM_T(FALLOFF_STOP) | OSK_MATANIM_T(FALLOFF_START_OPACITY) |
              OSK_MATANIM_T(FALLOFF_STOP_OPACITY)))) {
        f32 cs = s->falloff[0], ce = s->falloff[1], d = cs - ce;
        if (d > 1e-4f || d < -1e-4f) {
            blk[OSK_M_EXTRA0][0] = 1.0f / d;
            blk[OSK_M_EXTRA0][1] = -ce / d;
        } else {
            blk[OSK_M_EXTRA0][0] = 1e4f;
            blk[OSK_M_EXTRA0][1] = -cs * 1e4f;
        }
        blk[OSK_M_EXTRA0][2] = s->falloff[2];
        blk[OSK_M_EXTRA0][3] = s->falloff[3];
    }
    if (!effect && (m->flags & OSK_MAT_SPECULAR)) {
        if (t & (OSK_MATANIM_T(SPECULAR_COLOR) | OSK_MATANIM_T(SPECULAR_STRENGTH)))
            for (int c = 0; c < 3; c++) blk[OSK_M_SPEC][c] = s->specular[c];
        if (t & OSK_MATANIM_T(GLOSSINESS)) blk[OSK_M_SPEC][3] = s->specular[3] > 0.0f ? s->specular[3] : 1.0f;
    }
    if ((t & OSK_MATANIM_T(ALPHA_TEST_REF)) && (m->flags & OSK_MAT_ALPHA_TEST)) {
        f32 r = s->alpha_ref < 0.0f ? 0.0f : (s->alpha_ref >= 254.5f ? 280.0f : s->alpha_ref); /* (greater than 255 is nothing: all of it is gone) */
        blk[OSK_M_PARAMS][0] = r * (1.0f / 255.0f);
    }
}

/* The state a mesh with tracks of several is in goes along in the low four bits of its clock (osk/castart.h: 1..15). */
static inline u32 osk_matanim_state_bits(f32 seconds, u32 state) {
    u32 b;
    memcpy(&b, &seconds, sizeof b);
    return (b & ~15u) | (state & 15u);
}
/* Whether track t counts in `state` (0: nobody said, the idle one). */
static inline int osk_matanim_in(const OskMatAnimTrack *t, u32 state) { return !t->state || t->state == (state ? state : 2u); }

/* How near before `state` the state `was` came (0: it did not): what a clip leaves in the material stays there until another
 * one drives it (a bound sword's glow, 0.39 when it has formed, has no track in the clips after that). */
static inline u32 osk_matanim_before(u32 state, u32 was) {
    if (was >= state) return 0u;
    if (state >= 11u) return was >= 11u ? was : 0u; /* begin, loop, end */
    if (state == 8u || state == 9u) return was <= 2u ? was : 0u; /* a staff, a ward: from the idle one */
    if (state == 10u) return was == 9u || was == 6u ? was : 0u;  /* the ward goes away */
    if (state == 7u) return was <= 5u ? was : 0u;                /* a spell that goes on, instead of the cast */
    return was;
}

/* Evaluates `n` tracks (keys indexed by track.key_first into `keys`) at `clock` seconds and patches `blk` (a copy of the
 * material's rest block). */
static inline void osk_matanim_eval(f32 (*blk)[4], const OskMaterial *m, const OskMatAnimTrack *tracks, u32 n,
                                    const OskMatAnimKey *keys, f32 clock, u32 state) {
    OskMatAnimState s;
    osk_matanim_state_init(&s, m);
    const u32 now = state ? state : 2u;
    const OskMatAnimTrack *left[OSK_MATANIM_TARGET_COUNT] = {0};
    u32 others = 0;
    for (u32 i = 0; i < n; i++) {
        f32 v[3];
        const OskMatAnimTrack *t = &tracks[i];
        if (!osk_matanim_in(t, state)) {
            const u32 near = t->target < OSK_MATANIM_TARGET_COUNT ? osk_matanim_before(now, t->state) : 0u;
            if (near && (!left[t->target] || near > osk_matanim_before(now, left[t->target]->state))) left[t->target] = t, others = 1;
            continue;
        }
        osk_matanim_value(t, keys + t->key_first, osk_matanim_time(t, clock), v);
        osk_matanim_set(&s, t, v);
    }
    for (u32 k = 0; others && k < OSK_MATANIM_TARGET_COUNT; k++) {
        f32 v[3];
        const OskMatAnimTrack *t = left[k];
        if (!t || (s.touched & (1u << k))) continue;
        osk_matanim_value(t, keys + t->key_first, t->stop, v);
        osk_matanim_set(&s, t, v);
    }
    osk_matanim_patch(blk, m, &s);
}

#endif
