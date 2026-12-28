/* engine/anim runtime. See anim.h and docs/anim/anim_format.h.
 * Scalar reference implementation; the sampling loop is written over the AoSoA4 groups so a NEON version
 * (vld1q_s16 x2 -> vmovl/vcvt -> vmla -> vrsqrte + 1 Newton step -> 4 scattered stores) can replace the
 * inner group body without changing data or call sites. */
#include "anim/anim.h"

#include <math.h>
#include <string.h>

/* NEON path for the dynamic-channel loops (Vita: -mfpu=neon; also exercised on arm64 hosts). Define
 * OSK_ANIM_SCALAR to force the scalar reference path. Only ARMv7-compatible intrinsics are used. */
#if (defined(__ARM_NEON) || defined(__ARM_NEON__)) && !defined(OSK_ANIM_SCALAR)
#include <arm_neon.h>
#include "core/neon_cmp.h"
#define OSK_ANIM_USE_NEON 1
#else
#define OSK_ANIM_USE_NEON 0
#endif

static int s_anim_neon_opt; /* T-NEON2: default OFF (cpu_opt.txt / OSK_CPU_OPT) */
int osk_anim_simd(void) { return OSK_ANIM_USE_NEON; }
void osk_anim_set_neon_opt(int on) { s_anim_neon_opt = on != 0; }
int osk_anim_neon_opt(void) { return s_anim_neon_opt && OSK_ANIM_USE_NEON; }

enum { ROT_STATIC, TRANS_STATIC, SCALE_STATIC, ROT_DYN, TRANS_DYN, SCALE_DYN, TRACK_TABLES };

static void clip_track_tables(OskAnimClip *c) {
    const OskAnimHeader *h = c->hdr;
    const u32 offsets[TRACK_TABLES] = {h->rot_static_offset, h->trans_static_offset, h->scale_static_offset,
                                       h->rot_dyn_offset, h->trans_dyn_offset, h->scale_dyn_offset};
    for (int i = 0; i < TRACK_TABLES; i++) c->track_bones[i] = (const u16 *)(c->base + offsets[i]);
    c->remap = NULL;
    c->remapped_for = NULL;
}

/* ---- validation helpers ------------------------------------------------------------------------- */
static int in_payload(u32 total, u32 off, u64 len, u32 align) {
    if (align && (off & (align - 1))) return 0;
    return (u64)off + len <= (u64)total;
}

/* Dynamic channel lanes may be padding (OSK_ANIM_NO_BONE); static channels must name a real bone. */
static int bones_ok(const u16 *b, u32 n, u32 bone_limit, int allow_none) {
    for (u32 i = 0; i < n; i++)
        if (b[i] >= bone_limit && !(allow_none && b[i] == OSK_ANIM_NO_BONE)) return 0;
    return 1;
}

OskResult osk_anim_skeleton_bind(OskAnimSkeleton *out, const void *payload, u32 size, u64 key) {
    const OskSkelHeader *h = (const OskSkelHeader *)payload;
    const u8 *b = (const u8 *)payload;
    memset(out, 0, sizeof *out);
    if (!payload || size < sizeof(OskSkelHeader) || ((uintptr_t)payload & 3)) return OSK_ERR_FORMAT;
    if (h->magic != OSK_SKEL_MAGIC || h->version != OSK_SKEL_VERSION) return OSK_ERR_FORMAT;
    u32 n = h->bone_count, st = h->bone_stride, total = h->total_size;
    if (total > size || n == 0 || n > OSK_ANIM_MAX_BONES || st < n || (st & 3) || st > OSK_ANIM_MAX_BONES)
        return OSK_ERR_FORMAT;
    if (!in_payload(total, h->parent_offset, (u64)n * 2, 2) || !in_payload(total, h->name_hash_offset, (u64)n * 4, 4) ||
        !in_payload(total, h->lookup_offset, (u64)n * sizeof(OskSkelNameLookup), 4) ||
        !in_payload(total, h->bind_offset, (u64)st * 8 * 4, 4))
        return OSK_ERR_FORMAT;
    if ((h->flags & OSK_SKEL_F_EXTENDS) && (h->clip_bones == 0 || h->clip_bones >= n)) return OSK_ERR_FORMAT; /* T-CHARS4 */
    const s16 *par = (const s16 *)(b + h->parent_offset);
    for (u32 i = 0; i < n; i++)
        if (par[i] >= (s32)i || par[i] < -1) return OSK_ERR_FORMAT; /* parents strictly before children */
    const OskSkelNameLookup *lk = (const OskSkelNameLookup *)(b + h->lookup_offset);
    for (u32 i = 0; i < n; i++)
        if (lk[i].bone >= n || (i && lk[i].hash < lk[i - 1].hash)) return OSK_ERR_FORMAT;
    out->hdr = h;
    out->parent = par;
    out->name_hash = (const u32 *)(b + h->name_hash_offset);
    out->lookup = lk;
    out->bind = (const f32 *)(b + h->bind_offset);
    out->key = key;
    out->bone_count = n;
    out->bone_stride = st;
    if (h->lag_count && h->lag_count <= OSK_ANIM_LAGS && h->flags & OSK_SKEL_F_EXTENDS && in_payload(total, h->lag_offset, (u64)h->lag_count * sizeof(OskSkelLag), 4)) {
        const OskSkelLag *l = (const OskSkelLag *)(b + h->lag_offset);
        for (u32 i = 0; i < h->lag_count; i++)
            if (l[i].bone >= n || l[i].bone < h->clip_bones || par[l[i].bone] < 0 || (i && l[i].bone <= l[i - 1].bone)) return OSK_ERR_FORMAT;
        out->lag = l, out->lag_count = h->lag_count;
    }
    return OSK_OK;
}

OskResult osk_anim_clip_bind(OskAnimClip *out, const void *payload, u32 size) {
    const OskAnimHeader *h = (const OskAnimHeader *)payload;
    const u8 *b = (const u8 *)payload;
    memset(out, 0, sizeof *out);
    if (!payload || size < sizeof(OskAnimHeader) || ((uintptr_t)payload & 3)) return OSK_ERR_FORMAT;
    if (h->magic != OSK_ANIM_MAGIC || h->version != OSK_ANIM_VERSION) return OSK_ERR_FORMAT;
    const u32 total = h->total_size;
    const u32 rg = h->rot_groups, tg = h->trans_groups, sg = h->scale_groups;
    if (total > size || h->frame_count == 0 || !(h->fps > 0.0f) || !(h->duration >= 0.0f) ||
        h->skeleton_bones == 0 || h->skeleton_bones > OSK_ANIM_MAX_BONES || (h->frame_stride & 15) ||
        h->frame_stride < 32u * rg + 24u * tg + 8u * sg)
        return OSK_ERR_FORMAT;
    const u32 nb = h->skeleton_bones;
    if (!in_payload(total, h->rot_static_offset, (u64)h->rot_static_count * 2, 2) ||
        !in_payload(total, h->rot_static_data, (u64)h->rot_static_count * 8, 2) ||
        !in_payload(total, h->trans_static_offset, (u64)h->trans_static_count * 2, 2) ||
        !in_payload(total, h->trans_static_data, (u64)h->trans_static_count * 12, 4) ||
        !in_payload(total, h->scale_static_offset, (u64)h->scale_static_count * 2, 2) ||
        !in_payload(total, h->scale_static_data, (u64)h->scale_static_count * 4, 4) ||
        !in_payload(total, h->rot_dyn_offset, (u64)rg * 8, 2) || !in_payload(total, h->trans_dyn_offset, (u64)tg * 8, 2) ||
        !in_payload(total, h->trans_dequant_offset, (u64)tg * sizeof(OskAnimTransDequant), 4) ||
        !in_payload(total, h->scale_dyn_offset, (u64)sg * 8, 2) ||
        !in_payload(total, h->scale_dequant_offset, (u64)sg * sizeof(OskAnimScaleDequant), 4) ||
        !in_payload(total, h->frames_offset, (u64)h->frame_count * h->frame_stride, 4) ||
        !in_payload(total, h->events_offset, (u64)h->event_count * sizeof(OskAnimEvent), 4) ||
        !in_payload(total, h->events_text_offset, 0, 0) ||
        (h->root_key_count && !in_payload(total, h->root_key_offset, (u64)h->root_key_count * sizeof(OskAnimRootKey), 4)))
        return OSK_ERR_FORMAT;
    if (!bones_ok((const u16 *)(b + h->rot_static_offset), h->rot_static_count, nb, 0) ||
        !bones_ok((const u16 *)(b + h->trans_static_offset), h->trans_static_count, nb, 0) ||
        !bones_ok((const u16 *)(b + h->scale_static_offset), h->scale_static_count, nb, 0) ||
        !bones_ok((const u16 *)(b + h->rot_dyn_offset), rg * 4, nb, 1) ||
        !bones_ok((const u16 *)(b + h->trans_dyn_offset), tg * 4, nb, 1) ||
        !bones_ok((const u16 *)(b + h->scale_dyn_offset), sg * 4, nb, 1))
        return OSK_ERR_FORMAT;
    const OskAnimEvent *ev = (const OskAnimEvent *)(b + h->events_offset);
    for (u32 i = 0; i < h->event_count; i++) {
        u64 at = (u64)h->events_text_offset + ev[i].text_offset;
        if (at >= total || (i && ev[i].time < ev[i - 1].time)) return OSK_ERR_FORMAT;
        if (!memchr(b + at, 0, (size_t)(total - at))) return OSK_ERR_FORMAT;
    }
    out->hdr = h;
    out->base = b;
    out->duration = h->duration;
    out->fps = h->fps;
    out->frame_count = h->frame_count;
    clip_track_tables(out);
    return OSK_OK;
}

static int clip_rigs_compatible(const OskAnimClip *c, const OskAnimSkeleton *source, const OskAnimSkeleton *target) {
    if (!c->hdr || !source || !source->hdr || !target->hdr || c->hdr->skeleton_key != source->key) return 0;
    if (source->hdr == target->hdr && source->lag_count && c->hdr->skeleton_bones == source->hdr->clip_bones) return 1; /* its own, before what trails */
    if (c->hdr->skeleton_bones != source->bone_count) return 0;
    return source->bone_count == target->bone_count ||
           ((target->hdr->flags & OSK_SKEL_F_EXTENDS) && source->bone_count == target->hdr->clip_bones);
}

int osk_anim_clip_matches(const OskAnimClip *c, const OskAnimSkeleton *source, const OskAnimSkeleton *target) {
    if (c->remapped_for) return c->remapped_for == target->hdr;
    if (!clip_rigs_compatible(c, source, target)) return 0;
    if (source->hdr == target->hdr) return 1;
    return memcmp(source->name_hash, target->name_hash, source->bone_count * sizeof(u32)) == 0 &&
           memcmp(source->parent, target->parent, source->bone_count * sizeof(s16)) == 0;
}

u32 osk_anim_clip_remap_bytes(const OskAnimClip *c) {
    const OskAnimHeader *h = c->hdr;
    u32 count = h->rot_static_count + h->trans_static_count + h->scale_static_count +
                4u * (h->rot_groups + h->trans_groups + h->scale_groups);
    return (count ? count : 1) * sizeof(u16);
}

int osk_anim_clip_remap(OskAnimClip *out, const OskAnimClip *in, const OskAnimSkeleton *source,
                        const OskAnimSkeleton *target, u16 *storage) {
    OskAnimClip c = *in;
    if (!c.hdr) return 0;
    clip_track_tables(&c);
    if (osk_anim_clip_matches(&c, source, target)) { *out = c; return 1; }
    if (!storage || !clip_rigs_compatible(&c, source, target)) return 0;

    /* A local transform can move between indices when the named parent is also the same. */
    u16 to_bone[OSK_ANIM_MAX_BONES];
    u8 used[OSK_ANIM_MAX_BONES] = {0};
    for (u32 i = 0; i < source->bone_count; i++) {
        int bone = osk_anim_skeleton_find(target, source->name_hash[i]);
        int parent = source->parent[i];
        if (bone < 0 || used[bone] || target->parent[bone] != (parent < 0 ? -1 : to_bone[parent])) return 0;
        used[bone] = 1;
        to_bone[i] = (u16)bone;
    }

    const OskAnimHeader *h = c.hdr;
    const u32 counts[TRACK_TABLES] = {h->rot_static_count, h->trans_static_count, h->scale_static_count,
                                      4u * h->rot_groups, 4u * h->trans_groups, 4u * h->scale_groups};
    u16 *dst = storage;
    for (int t = 0; t < TRACK_TABLES; t++) {
        const u16 *src = c.track_bones[t];
        c.track_bones[t] = dst;
        for (u32 i = 0; i < counts[t]; i++) dst[i] = src[i] == OSK_ANIM_NO_BONE ? OSK_ANIM_NO_BONE : to_bone[src[i]];
        dst += counts[t];
    }
    c.remap = storage;
    c.remapped_for = target->hdr;
    *out = c;
    return 1;
}

int osk_anim_skeleton_find(const OskAnimSkeleton *s, u32 hash) {
    u32 lo = 0, hi = s->bone_count;
    while (lo < hi) {
        u32 mid = (lo + hi) >> 1;
        if (s->lookup[mid].hash < hash) lo = mid + 1;
        else hi = mid;
    }
    return (lo < s->bone_count && s->lookup[lo].hash == hash) ? (int)s->lookup[lo].bone : -1;
}

void osk_anim_pose_bind(const OskAnimSkeleton *s, OskAnimPose *p) {
    const u32 st = s->bone_stride;
    const size_t n = (size_t)st * sizeof(f32);
    memcpy(p->qx, s->bind + 0 * st, n);
    memcpy(p->qy, s->bind + 1 * st, n);
    memcpy(p->qz, s->bind + 2 * st, n);
    memcpy(p->qw, s->bind + 3 * st, n);
    memcpy(p->tx, s->bind + 4 * st, n);
    memcpy(p->ty, s->bind + 5 * st, n);
    memcpy(p->tz, s->bind + 6 * st, n);
    memcpy(p->s, s->bind + 7 * st, n);
}

f32 osk_anim_time(const OskAnimClip *c, f32 t, int loop) {
    const f32 d = c->duration;
    if (!(d > 0.0f)) return 0.0f;
    if (loop) {
        t = fmodf(t, d);
        if (t < 0.0f) t += d;
        return t;
    }
    return t < 0.0f ? 0.0f : (t > d ? d : t);
}

/* ---- sampling ----------------------------------------------------------------------------------- */
static inline u32 lane_bone(u16 b) { return b > OSK_ANIM_SINK ? OSK_ANIM_SINK : b; }

void osk_anim_sample(const OskAnimClip *c, f32 t, OskAnimPose *p) {
    const OskAnimHeader *h = c->hdr;
    const u8 *b = c->base;
    /* static channels */
    {
        const u16 *bn = c->track_bones[ROT_STATIC];
        const s16 *q = (const s16 *)(b + h->rot_static_data);
        for (u32 i = 0; i < h->rot_static_count; i++, q += 4) {
            f32 x = q[0], y = q[1], z = q[2], w = q[3];
            f32 inv = 1.0f / sqrtf(x * x + y * y + z * z + w * w + 1e-30f);
            u32 k = bn[i];
            p->qx[k] = x * inv; p->qy[k] = y * inv; p->qz[k] = z * inv; p->qw[k] = w * inv;
        }
        bn = c->track_bones[TRANS_STATIC];
        const f32 *v = (const f32 *)(b + h->trans_static_data);
        for (u32 i = 0; i < h->trans_static_count; i++, v += 3) {
            u32 k = bn[i];
            p->tx[k] = v[0]; p->ty[k] = v[1]; p->tz[k] = v[2];
        }
        bn = c->track_bones[SCALE_STATIC];
        v = (const f32 *)(b + h->scale_static_data);
        for (u32 i = 0; i < h->scale_static_count; i++) p->s[bn[i]] = v[i];
    }
    /* key pair */
    const u32 last = c->frame_count - 1;
    f32 fp = t * c->fps;
    if (!(fp > 0.0f)) fp = 0.0f; /* also catches NaN */
    if (fp > (f32)last) fp = (f32)last;
    u32 f0 = (u32)fp;
    if (f0 > last) f0 = last;
    const u32 f1 = f0 < last ? f0 + 1 : last;
    const f32 al = fp - (f32)f0;
    const u8 *k0 = b + h->frames_offset + (size_t)f0 * h->frame_stride;
    const u8 *k1 = b + h->frames_offset + (size_t)f1 * h->frame_stride;

    /* dynamic rotations: AoSoA4 groups of s16 x[4] y[4] z[4] w[4] */
    {
        const f32 wa = (1.0f - al) * (1.0f / 32767.0f), wb = al * (1.0f / 32767.0f);
        const u16 *bn = c->track_bones[ROT_DYN];
        const s16 *A = (const s16 *)k0, *B = (const s16 *)k1;
#if OSK_ANIM_USE_NEON
        const float32x4_t va = vdupq_n_f32(wa), vb = vdupq_n_f32(wb), eps = vdupq_n_f32(1e-30f);
        for (u32 g = 0; g < h->rot_groups; g++, A += 16, B += 16, bn += 4) {
            const int16x8_t a01 = vld1q_s16(A), a23 = vld1q_s16(A + 8), b01 = vld1q_s16(B), b23 = vld1q_s16(B + 8);
            float32x4_t x = vmulq_f32(vcvtq_f32_s32(vmovl_s16(vget_low_s16(a01))), va);
            float32x4_t y = vmulq_f32(vcvtq_f32_s32(vmovl_s16(vget_high_s16(a01))), va);
            float32x4_t z = vmulq_f32(vcvtq_f32_s32(vmovl_s16(vget_low_s16(a23))), va);
            float32x4_t w = vmulq_f32(vcvtq_f32_s32(vmovl_s16(vget_high_s16(a23))), va);
            x = vmlaq_f32(x, vcvtq_f32_s32(vmovl_s16(vget_low_s16(b01))), vb);
            y = vmlaq_f32(y, vcvtq_f32_s32(vmovl_s16(vget_high_s16(b01))), vb);
            z = vmlaq_f32(z, vcvtq_f32_s32(vmovl_s16(vget_low_s16(b23))), vb);
            w = vmlaq_f32(w, vcvtq_f32_s32(vmovl_s16(vget_high_s16(b23))), vb);
            float32x4_t n2 = vmlaq_f32(vmlaq_f32(vmlaq_f32(vmlaq_f32(eps, x, x), y, y), z, z), w, w);
            float32x4_t r = vrsqrteq_f32(n2); /* estimate + 2 Newton-Raphson steps (~1e-7 relative) */
            r = vmulq_f32(r, vrsqrtsq_f32(vmulq_f32(n2, r), r));
            r = vmulq_f32(r, vrsqrtsq_f32(vmulq_f32(n2, r), r));
            f32 ox[4], oy[4], oz[4], ow[4];
            vst1q_f32(ox, vmulq_f32(x, r));
            vst1q_f32(oy, vmulq_f32(y, r));
            vst1q_f32(oz, vmulq_f32(z, r));
            vst1q_f32(ow, vmulq_f32(w, r));
            for (u32 l = 0; l < 4; l++) {
                u32 k = lane_bone(bn[l]);
                p->qx[k] = ox[l]; p->qy[k] = oy[l]; p->qz[k] = oz[l]; p->qw[k] = ow[l];
            }
        }
#else
        for (u32 g = 0; g < h->rot_groups; g++, A += 16, B += 16, bn += 4) {
            for (u32 l = 0; l < 4; l++) {
                f32 x = A[l] * wa + B[l] * wb;
                f32 y = A[4 + l] * wa + B[4 + l] * wb;
                f32 z = A[8 + l] * wa + B[8 + l] * wb;
                f32 w = A[12 + l] * wa + B[12 + l] * wb;
                f32 inv = 1.0f / sqrtf(x * x + y * y + z * z + w * w + 1e-30f);
                u32 k = lane_bone(bn[l]);
                p->qx[k] = x * inv; p->qy[k] = y * inv; p->qz[k] = z * inv; p->qw[k] = w * inv;
            }
        }
#endif
    }
    /* dynamic translations: groups of u16 x[4] y[4] z[4], v = bias + q * scale */
    {
        const f32 wa = 1.0f - al, wb = al;
        const u16 *bn = c->track_bones[TRANS_DYN];
        const OskAnimTransDequant *dq = (const OskAnimTransDequant *)(b + h->trans_dequant_offset);
        const u16 *A = (const u16 *)(k0 + 32u * h->rot_groups), *B = (const u16 *)(k1 + 32u * h->rot_groups);
#if OSK_ANIM_USE_NEON
        const float32x4_t va = vdupq_n_f32(wa), vb = vdupq_n_f32(wb);
        for (u32 g = 0; g < h->trans_groups; g++, A += 12, B += 12, bn += 4, dq++) {
            f32 o[3][4];
            for (int ax = 0; ax < 3; ax++) {
                float32x4_t q = vmulq_f32(vcvtq_f32_u32(vmovl_u16(vld1_u16(A + 4 * ax))), va);
                q = vmlaq_f32(q, vcvtq_f32_u32(vmovl_u16(vld1_u16(B + 4 * ax))), vb);
                vst1q_f32(o[ax], vmlaq_f32(vld1q_f32(dq->bias[ax]), q, vld1q_f32(dq->scale[ax])));
            }
            for (u32 l = 0; l < 4; l++) {
                u32 k = lane_bone(bn[l]);
                p->tx[k] = o[0][l]; p->ty[k] = o[1][l]; p->tz[k] = o[2][l];
            }
        }
#else
        for (u32 g = 0; g < h->trans_groups; g++, A += 12, B += 12, bn += 4, dq++) {
            for (u32 l = 0; l < 4; l++) {
                u32 k = lane_bone(bn[l]);
                p->tx[k] = dq->bias[0][l] + (A[l] * wa + B[l] * wb) * dq->scale[0][l];
                p->ty[k] = dq->bias[1][l] + (A[4 + l] * wa + B[4 + l] * wb) * dq->scale[1][l];
                p->tz[k] = dq->bias[2][l] + (A[8 + l] * wa + B[8 + l] * wb) * dq->scale[2][l];
            }
        }
#endif
    }
    /* dynamic scale (rare in Skyrim) */
    if (h->scale_groups) {
        const f32 wa = 1.0f - al, wb = al;
        const u16 *bn = c->track_bones[SCALE_DYN];
        const OskAnimScaleDequant *dq = (const OskAnimScaleDequant *)(b + h->scale_dequant_offset);
        const u32 off = 32u * h->rot_groups + 24u * h->trans_groups;
        const u16 *A = (const u16 *)(k0 + off), *B = (const u16 *)(k1 + off);
        for (u32 g = 0; g < h->scale_groups; g++, A += 4, B += 4, bn += 4, dq++)
            for (u32 l = 0; l < 4; l++) p->s[lane_bone(bn[l])] = dq->bias[l] + (A[l] * wa + B[l] * wb) * dq->scale[l];
    }
}

void osk_anim_blend(OskAnimPose *out, const OskAnimPose *a, const OskAnimPose *b, f32 w, u32 n) {
    const f32 wa = 1.0f - w;
    if (n > OSK_ANIM_MAX_BONES) n = OSK_ANIM_MAX_BONES;
    u32 i = 0;
#if OSK_ANIM_USE_NEON
    if (s_anim_neon_opt) {
        const float32x4_t vwa = vdupq_n_f32(wa), vw = vdupq_n_f32(w), vnw = vdupq_n_f32(-w);
        const float32x4_t vzero = vdupq_n_f32(0.0f), veps = vdupq_n_f32(1e-30f);
        for (; i + 4 <= n; i += 4) {
            float32x4_t aqx = vld1q_f32(a->qx + i), aqy = vld1q_f32(a->qy + i);
            float32x4_t aqz = vld1q_f32(a->qz + i), aqw = vld1q_f32(a->qw + i);
            float32x4_t bqx = vld1q_f32(b->qx + i), bqy = vld1q_f32(b->qy + i);
            float32x4_t bqz = vld1q_f32(b->qz + i), bqw = vld1q_f32(b->qw + i);
            float32x4_t d = vmulq_f32(aqx, bqx);
            d = vmlaq_f32(d, aqy, bqy);
            d = vmlaq_f32(d, aqz, bqz);
            d = vmlaq_f32(d, aqw, bqw);
            float32x4_t vwb = vbslq_f32(osk_vcltq_f32(d, vzero), vnw, vw);
            float32x4_t x = vmlaq_f32(vmulq_f32(aqx, vwa), bqx, vwb);
            float32x4_t y = vmlaq_f32(vmulq_f32(aqy, vwa), bqy, vwb);
            float32x4_t z = vmlaq_f32(vmulq_f32(aqz, vwa), bqz, vwb);
            float32x4_t q = vmlaq_f32(vmulq_f32(aqw, vwa), bqw, vwb);
            float32x4_t n2 = vmlaq_f32(vmlaq_f32(vmlaq_f32(vmlaq_f32(veps, x, x), y, y), z, z), q, q);
            float32x4_t r = vrsqrteq_f32(n2); /* 2 Newton-Raphson steps (~1e-7 relative) */
            r = vmulq_f32(r, vrsqrtsq_f32(vmulq_f32(n2, r), r));
            r = vmulq_f32(r, vrsqrtsq_f32(vmulq_f32(n2, r), r));
            vst1q_f32(out->qx + i, vmulq_f32(x, r));
            vst1q_f32(out->qy + i, vmulq_f32(y, r));
            vst1q_f32(out->qz + i, vmulq_f32(z, r));
            vst1q_f32(out->qw + i, vmulq_f32(q, r));
            vst1q_f32(out->tx + i, vmlaq_f32(vmulq_f32(vld1q_f32(a->tx + i), vwa), vld1q_f32(b->tx + i), vw));
            vst1q_f32(out->ty + i, vmlaq_f32(vmulq_f32(vld1q_f32(a->ty + i), vwa), vld1q_f32(b->ty + i), vw));
            vst1q_f32(out->tz + i, vmlaq_f32(vmulq_f32(vld1q_f32(a->tz + i), vwa), vld1q_f32(b->tz + i), vw));
            vst1q_f32(out->s + i, vmlaq_f32(vmulq_f32(vld1q_f32(a->s + i), vwa), vld1q_f32(b->s + i), vw));
        }
    }
#endif
    for (; i < n; i++) {
        f32 d = a->qx[i] * b->qx[i] + a->qy[i] * b->qy[i] + a->qz[i] * b->qz[i] + a->qw[i] * b->qw[i];
        f32 wb = d < 0.0f ? -w : w;
        f32 x = a->qx[i] * wa + b->qx[i] * wb;
        f32 y = a->qy[i] * wa + b->qy[i] * wb;
        f32 z = a->qz[i] * wa + b->qz[i] * wb;
        f32 q = a->qw[i] * wa + b->qw[i] * wb;
        f32 inv = 1.0f / sqrtf(x * x + y * y + z * z + q * q + 1e-30f);
        out->qx[i] = x * inv; out->qy[i] = y * inv; out->qz[i] = z * inv; out->qw[i] = q * inv;
        out->tx[i] = a->tx[i] * wa + b->tx[i] * w;
        out->ty[i] = a->ty[i] * wa + b->ty[i] * w;
        out->tz[i] = a->tz[i] * wa + b->tz[i] * w;
        out->s[i] = a->s[i] * wa + b->s[i] * w;
    }
}

/* ---- matrices ----------------------------------------------------------------------------------- */
static void local_matrix(const OskAnimPose *p, u32 i, f32 *m) {
    const f32 x = p->qx[i], y = p->qy[i], z = p->qz[i], w = p->qw[i], s = p->s[i];
    const f32 xx = x * x, yy = y * y, zz = z * z, xy = x * y, xz = x * z, yz = y * z, wx = w * x, wy = w * y, wz = w * z;
    m[0] = (1.0f - 2.0f * (yy + zz)) * s; m[1] = 2.0f * (xy - wz) * s;          m[2] = 2.0f * (xz + wy) * s;          m[3] = p->tx[i];
    m[4] = 2.0f * (xy + wz) * s;          m[5] = (1.0f - 2.0f * (xx + zz)) * s; m[6] = 2.0f * (yz - wx) * s;          m[7] = p->ty[i];
    m[8] = 2.0f * (xz - wy) * s;          m[9] = 2.0f * (yz + wx) * s;          m[10] = (1.0f - 2.0f * (xx + yy)) * s; m[11] = p->tz[i];
}

static void mat34_mul_scalar(const f32 *a, const f32 *b, f32 *o) {
    for (int r = 0; r < 3; r++) {
        const f32 a0 = a[r * 4], a1 = a[r * 4 + 1], a2 = a[r * 4 + 2];
        o[r * 4 + 0] = a0 * b[0] + a1 * b[4] + a2 * b[8];
        o[r * 4 + 1] = a0 * b[1] + a1 * b[5] + a2 * b[9];
        o[r * 4 + 2] = a0 * b[2] + a1 * b[6] + a2 * b[10];
        o[r * 4 + 3] = a0 * b[3] + a1 * b[7] + a2 * b[11] + a[r * 4 + 3];
    }
}

#if OSK_ANIM_USE_NEON
/* Pure ARMv7-compatible NEON 3x4 affine multiply: 0 ARM<->NEON transfers; translation lane isolated via mask. */
static inline void mat34_mul_neon(const f32 *a, const f32 *b, f32 *o) {
    static const u32 k_tmask[4] = {0u, 0u, 0u, 0xFFFFFFFFu};
    const uint32x4_t tmask = vld1q_u32(k_tmask);
    const float32x4_t b0 = vld1q_f32(b);
    const float32x4_t b1 = vld1q_f32(b + 4);
    const float32x4_t b2 = vld1q_f32(b + 8);
    for (int r = 0; r < 3; r++) {
        const float32x4_t ar = vld1q_f32(a + r * 4);
        const float32x2_t lo = vget_low_f32(ar), hi = vget_high_f32(ar);
        float32x4_t acc = vreinterpretq_f32_u32(vandq_u32(vreinterpretq_u32_f32(ar), tmask));
        acc = vmlaq_lane_f32(acc, b0, lo, 0);
        acc = vmlaq_lane_f32(acc, b1, lo, 1);
        acc = vmlaq_lane_f32(acc, b2, hi, 0);
        vst1q_f32(o + r * 4, acc);
    }
}
#endif

void osk_anim_model_matrices(const OskAnimSkeleton *s, const OskAnimPose *p, OskAnimMat34 *out) {
#if OSK_ANIM_USE_NEON
    if (s_anim_neon_opt) {
        for (u32 i = 0; i < s->bone_count; i++) {
            const s32 par = s->parent[i];
            if (par < 0) {
                local_matrix(p, i, out[i]);
            } else {
                f32 l[12];
                local_matrix(p, i, l);
                mat34_mul_neon(out[par], l, out[i]);
            }
        }
        return;
    }
#endif
    for (u32 i = 0; i < s->bone_count; i++) {
        const s32 par = s->parent[i];
        if (par < 0) {
            local_matrix(p, i, out[i]);
        } else {
            f32 l[12];
            local_matrix(p, i, l);
            mat34_mul_scalar(out[par], l, out[i]);
        }
    }
}

void osk_anim_skin_matrices(const OskAnimMat34 *model, const u16 *palette_bone, const OskAnimMat34 *inv_bind, u32 count,
                            OskAnimMat34 *out) {
#if OSK_ANIM_USE_NEON
    if (s_anim_neon_opt) {
        for (u32 i = 0; i < count; i++) {
            if (i + 1 < count) {
                __builtin_prefetch(model[palette_bone[i + 1]]);
                __builtin_prefetch(inv_bind[i + 1]);
            }
            mat34_mul_neon(model[palette_bone[i]], inv_bind[i], out[i]);
        }
        return;
    }
#endif
    for (u32 i = 0; i < count; i++) mat34_mul_scalar(model[palette_bone[i]], inv_bind[i], out[i]);
}

/* ---- events ------------------------------------------------------------------------------------- */
const char *osk_anim_event_text(const OskAnimClip *c, const OskAnimEvent *ev) {
    return (const char *)(c->base + c->hdr->events_text_offset + ev->text_offset);
}

static u32 first_event_at_or_after(const OskAnimEvent *ev, u32 n, f32 t) {
    u32 lo = 0, hi = n;
    while (lo < hi) {
        u32 mid = (lo + hi) >> 1;
        if (ev[mid].time < t) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

/* Fires events with lo <= time < hi (time <= hi when incl_hi). */
static u32 fire_range(const OskAnimClip *c, f32 lo, f32 hi, int incl_hi, OskAnimEventFn fn, void *user) {
    const OskAnimEvent *ev = (const OskAnimEvent *)(c->base + c->hdr->events_offset);
    const u32 n = c->hdr->event_count;
    u32 fired = 0;
    for (u32 i = first_event_at_or_after(ev, n, lo); i < n; i++) {
        if (incl_hi ? ev[i].time > hi : ev[i].time >= hi) break;
        if (fn) fn(user, &ev[i], osk_anim_event_text(c, &ev[i]));
        fired++;
    }
    return fired;
}

u32 osk_anim_events(const OskAnimClip *c, f32 t0, f32 dt, int loop, OskAnimEventFn fn, void *user) {
    const f32 d = c->duration;
    if (!c->hdr->event_count || !(dt > 0.0f)) return 0;
    if (!loop || !(d > 0.0f)) {
        f32 lo = t0 < 0.0f ? 0.0f : t0;
        if (lo >= d && d > 0.0f) return 0; /* already finished: the end event fired on the call that reached it */
        f32 hi = t0 + dt;
        if (hi >= d) return fire_range(c, lo, d, 1, fn, user);
        return fire_range(c, lo, hi, 0, fn, user);
    }
    f32 cur = osk_anim_time(c, t0, 1), rem = dt;
    u32 fired = 0;
    for (int wraps = 0; rem > 0.0f && wraps <= 8; wraps++) {
        if (cur + rem < d) {
            fired += fire_range(c, cur, cur + rem, 0, fn, user);
            break;
        }
        fired += fire_range(c, cur, d, 1, fn, user);
        rem -= d - cur;
        cur = 0.0f;
    }
    return fired;
}

/* ---- single bone / root motion ------------------------------------------------------------------ */
int osk_anim_sample_bone(const OskAnimClip *c, u32 bone, f32 t, f32 q[4], f32 tr[3]) {
    const OskAnimHeader *h = c->hdr;
    const u8 *b = c->base;
    int found = 0;
    const u32 last = c->frame_count - 1;
    f32 fp = t * c->fps;
    if (!(fp > 0.0f)) fp = 0.0f;
    if (fp > (f32)last) fp = (f32)last;
    u32 f0 = (u32)fp;
    if (f0 > last) f0 = last;
    const u32 f1 = f0 < last ? f0 + 1 : last;
    const f32 al = fp - (f32)f0;
    const u8 *k0 = b + h->frames_offset + (size_t)f0 * h->frame_stride;
    const u8 *k1 = b + h->frames_offset + (size_t)f1 * h->frame_stride;
    const u16 *bn = c->track_bones[ROT_STATIC];
    for (u32 i = 0; i < h->rot_static_count; i++)
        if (bn[i] == bone) {
            const s16 *v = (const s16 *)(b + h->rot_static_data) + i * 4;
            f32 x = v[0], y = v[1], z = v[2], w = v[3], inv = 1.0f / sqrtf(x * x + y * y + z * z + w * w + 1e-30f);
            q[0] = x * inv; q[1] = y * inv; q[2] = z * inv; q[3] = w * inv;
            found = 1;
        }
    bn = c->track_bones[ROT_DYN];
    for (u32 i = 0; i < h->rot_groups * 4u; i++)
        if (bn[i] == bone) {
            const s16 *A = (const s16 *)k0 + (i / 4) * 16 + (i % 4), *B = (const s16 *)k1 + (i / 4) * 16 + (i % 4);
            f32 v[4], l2 = 0;
            for (int k = 0; k < 4; k++) { v[k] = A[4 * k] * (1.0f - al) + B[4 * k] * al; l2 += v[k] * v[k]; }
            f32 inv = 1.0f / sqrtf(l2 + 1e-30f);
            for (int k = 0; k < 4; k++) q[k] = v[k] * inv;
            found = 1;
        }
    bn = c->track_bones[TRANS_STATIC];
    for (u32 i = 0; i < h->trans_static_count; i++)
        if (bn[i] == bone) {
            const f32 *v = (const f32 *)(b + h->trans_static_data) + i * 3;
            tr[0] = v[0]; tr[1] = v[1]; tr[2] = v[2];
            found = 1;
        }
    bn = c->track_bones[TRANS_DYN];
    const OskAnimTransDequant *dq = (const OskAnimTransDequant *)(b + h->trans_dequant_offset);
    for (u32 i = 0; i < h->trans_groups * 4u; i++)
        if (bn[i] == bone) {
            const u16 *A = (const u16 *)(k0 + 32u * h->rot_groups) + (i / 4) * 12 + (i % 4);
            const u16 *B = (const u16 *)(k1 + 32u * h->rot_groups) + (i / 4) * 12 + (i % 4);
            for (int k = 0; k < 3; k++)
                tr[k] = dq[i / 4].bias[k][i % 4] + (A[4 * k] * (1.0f - al) + B[4 * k] * al) * dq[i / 4].scale[k][i % 4];
            found = 1;
        }
    return found;
}

typedef struct RootSample { f32 p[3]; f32 yaw; } RootSample;

static RootSample root_at(const OskAnimClip *c, const OskAnimSkeleton *s, f32 t) {
    RootSample r = {{0, 0, 0}, 0};
    const OskAnimHeader *h = c->hdr;
    if ((h->flags & OSK_ANIM_F_ROOT_MOTION) && h->root_key_count) {
        const OskAnimRootKey *k = (const OskAnimRootKey *)(c->base + h->root_key_offset);
        u32 n = h->root_key_count, i = 0;
        while (i + 1 < n && k[i + 1].time <= t) i++;
        if (i + 1 >= n || t <= k[i].time) {
            const OskAnimRootKey *e = (t <= k[0].time) ? &k[0] : &k[i];
            r.p[0] = e->pos[0]; r.p[1] = e->pos[1]; r.p[2] = e->pos[2]; r.yaw = e->yaw;
            return r;
        }
        f32 span = k[i + 1].time - k[i].time, a = span > 0.0f ? (t - k[i].time) / span : 0.0f;
        for (int j = 0; j < 3; j++) r.p[j] = k[i].pos[j] + (k[i + 1].pos[j] - k[i].pos[j]) * a;
        r.yaw = k[i].yaw + (k[i + 1].yaw - k[i].yaw) * a;
        return r;
    }
    u32 root = s && s->hdr ? s->hdr->root_bone : 0;
    f32 q[4] = {0, 0, 0, 1}, tr[3] = {0, 0, 0};
    if (s && s->hdr && root < s->bone_count) {
        const u32 st = s->bone_stride;
        for (int k = 0; k < 4; k++) q[k] = s->bind[k * st + root];
        for (int k = 0; k < 3; k++) tr[k] = s->bind[(4 + k) * st + root];
    }
    osk_anim_sample_bone(c, root, t, q, tr);
    r.p[0] = tr[0]; r.p[1] = tr[1]; r.p[2] = tr[2];
    r.yaw = atan2f(2.0f * (q[3] * q[2] + q[0] * q[1]), 1.0f - 2.0f * (q[1] * q[1] + q[2] * q[2]));
    return r;
}

static void root_accum(RootSample a, RootSample b, f32 dpos[3], f32 *dyaw) {
    for (int k = 0; k < 3; k++) dpos[k] += b.p[k] - a.p[k];
    f32 d = b.yaw - a.yaw;
    while (d > 3.14159265f) d -= 6.28318531f;
    while (d < -3.14159265f) d += 6.28318531f;
    *dyaw += d;
}

void osk_anim_root_motion(const OskAnimClip *c, const OskAnimSkeleton *s, f32 t0, f32 dt, int loop, f32 dpos[3],
                          f32 *dyaw) {
    dpos[0] = dpos[1] = dpos[2] = 0.0f;
    *dyaw = 0.0f;
    const f32 d = c->duration;
    if (!(dt > 0.0f) || !(d > 0.0f)) return;
    if (!loop) {
        f32 a = osk_anim_time(c, t0, 0), b = osk_anim_time(c, t0 + dt, 0);
        root_accum(root_at(c, s, a), root_at(c, s, b), dpos, dyaw);
        return;
    }
    f32 cur = osk_anim_time(c, t0, 1), rem = dt;
    for (int wraps = 0; rem > 0.0f && wraps <= 8; wraps++) {
        if (cur + rem < d) {
            root_accum(root_at(c, s, cur), root_at(c, s, cur + rem), dpos, dyaw);
            break;
        }
        root_accum(root_at(c, s, cur), root_at(c, s, d), dpos, dyaw);
        rem -= d - cur;
        cur = 0.0f;
    }
}

/* ---- bones that trail behind (BSLagBoneController) */
static void lag_quat(const f32 *m, f32 s, f32 q[4]) { /* of a 3x4 matrix that turns and grows by 1 / s */
    const f32 a = m[0] * s, b = m[5] * s, c = m[10] * s, t = a + b + c;
    if (t > 0.f) {
        const f32 r = sqrtf(t + 1.f), k = 0.5f / r;
        q[3] = 0.5f * r, q[0] = (m[9] - m[6]) * s * k, q[1] = (m[2] - m[8]) * s * k, q[2] = (m[4] - m[1]) * s * k;
    } else if (a >= b && a >= c) {
        const f32 r = sqrtf(fmaxf(1.f + a - b - c, 1e-12f)), k = 0.5f / r;
        q[0] = 0.5f * r, q[1] = (m[1] + m[4]) * s * k, q[2] = (m[2] + m[8]) * s * k, q[3] = (m[9] - m[6]) * s * k;
    } else if (b >= c) {
        const f32 r = sqrtf(fmaxf(1.f + b - a - c, 1e-12f)), k = 0.5f / r;
        q[1] = 0.5f * r, q[0] = (m[1] + m[4]) * s * k, q[2] = (m[6] + m[9]) * s * k, q[3] = (m[2] - m[8]) * s * k;
    } else {
        const f32 r = sqrtf(fmaxf(1.f + c - a - b, 1e-12f)), k = 0.5f / r;
        q[2] = 0.5f * r, q[0] = (m[2] + m[8]) * s * k, q[1] = (m[6] + m[9]) * s * k, q[3] = (m[4] - m[1]) * s * k;
    }
}
static void lag_mul(const f32 a[4], const f32 b[4], f32 o[4]) {
    o[0] = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    o[1] = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    o[2] = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
    o[3] = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
}
static void lag_put(const f32 *parent, const f32 t[3], const f32 q[4], f32 grow, f32 *out) { /* parent x (turned, moved, grown) */
    const f32 x = q[0], y = q[1], z = q[2], w = q[3];
    const f32 r[9] = {1.f - 2.f * (y * y + z * z), 2.f * (x * y - z * w), 2.f * (x * z + y * w), 2.f * (x * y + z * w), 1.f - 2.f * (x * x + z * z),
                      2.f * (y * z - x * w), 2.f * (x * z - y * w), 2.f * (y * z + x * w), 1.f - 2.f * (x * x + y * y)};
    for (int i = 0; i < 3; i++) {
        const f32 *p = parent + i * 4;
        for (int c = 0; c < 3; c++) out[i * 4 + c] = (p[0] * r[c] + p[1] * r[3 + c] + p[2] * r[6 + c]) * grow;
        out[i * 4 + 3] = p[0] * t[0] + p[1] * t[1] + p[2] * t[2] + p[3];
    }
}
void osk_anim_lag(const OskAnimSkeleton *s, OskAnimLagState *st, const f32 world[12], f32 dt, OskAnimMat34 *model) {
    if (!s->lag_count) return;
    const f32 *B = s->bind;
    const u32 w = s->bone_stride;
    for (u32 i = s->hdr->clip_bones, l = 0; i < s->bone_count; i++) {
        const f32 rest_q[4] = {B[i], B[w + i], B[2 * w + i], B[3 * w + i]}, rest_t[3] = {B[4 * w + i], B[5 * w + i], B[6 * w + i]};
        const f32 *pm = model[s->parent[i] < 0 ? 0 : s->parent[i]];
        if (l >= s->lag_count || s->lag[l].bone != i) { lag_put(pm, rest_t, rest_q, B[7 * w + i], model[i]); continue; }
        const OskSkelLag *g = &s->lag[l];
        OskAnimLagState *a = &st[l++];
        f32 P[12], pq[4], to[3], t[3], q[4];
        for (int r = 0; r < 3; r++) {
            for (int c = 0; c < 4; c++) P[r * 4 + c] = world[r * 4] * pm[c] + world[r * 4 + 1] * pm[4 + c] + world[r * 4 + 2] * pm[8 + c];
            P[r * 4 + 3] += world[r * 4 + 3];
        }
        const f32 grown = sqrtf(P[0] * P[0] + P[4] * P[4] + P[8] * P[8]), by = grown > 1e-6f ? 1.f / grown : 0.f;
        lag_quat(P, by, pq);
        for (int r = 0; r < 3; r++) to[r] = P[r * 4] * rest_t[0] + P[r * 4 + 1] * rest_t[1] + P[r * 4 + 2] * rest_t[2] + P[r * 4 + 3];
        memcpy(t, rest_t, sizeof t), memcpy(q, rest_q, sizeof q);
        if (dt <= 0.f) {
            memcpy(a->pos, to, sizeof to), lag_mul(pq, rest_q, a->q);
        } else {
            if (g->move > 0.f) {
                f32 d[3] = {to[0] - a->pos[0], to[1] - a->pos[1], to[2] - a->pos[2]};
                const f32 far = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), step = g->move * dt < 1.f ? g->move * dt : 1.f;
                const f32 over = far > g->most ? (far - g->most) / far : 0.f; /* that much of the way at once */
                for (int k = 0; k < 3; k++) a->pos[k] = step > far ? to[k] : a->pos[k] + d[k] * (over + (1.f - over) * step);
                for (int k = 0; k < 3; k++) d[k] = a->pos[k] - P[k * 4 + 3];
                for (int k = 0; k < 3; k++) t[k] = (P[k] * d[0] + P[4 + k] * d[1] + P[8 + k] * d[2]) * by * by;
            } else memcpy(a->pos, to, sizeof to);
            if (g->turn > 0.f) {
                const f32 back[4] = {-pq[0], -pq[1], -pq[2], pq[3]}, u = g->turn * dt < 1.f ? g->turn * dt : 1.f;
                f32 h[4], c = 0.f, n = 0.f;
                lag_mul(back, a->q, h);
                for (int k = 0; k < 4; k++) c += h[k] * rest_q[k];
                const f32 sign = c < 0.f ? -1.f : 1.f, an = acosf(fminf(fabsf(c), 1.f)), sn = sinf(an);
                const f32 k0 = sn > 1e-3f ? sinf((1.f - u) * an) / sn : 1.f - u, k1 = (sn > 1e-3f ? sinf(u * an) / sn : u) * sign;
                for (int k = 0; k < 4; k++) q[k] = h[k] * k0 + rest_q[k] * k1, n += q[k] * q[k];
                n = n > 1e-12f ? 1.f / sqrtf(n) : 0.f;
                for (int k = 0; k < 4; k++) q[k] = n > 0.f ? q[k] * n : rest_q[k];
            }
            lag_mul(pq, q, a->q);
        }
        lag_put(pm, t, q, B[7 * w + i], model[i]);
    }
}
