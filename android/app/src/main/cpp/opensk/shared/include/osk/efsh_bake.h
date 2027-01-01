/* The particles of an effect shader (EFSH) with their palette already looked up.
 *
 * Skyrim takes the colour and the alpha of a burning dragon's flames from a palette, at every pixel, with the particle's own colour and
 * alpha as the row. All of those depend only on how far the particle is through its life. So the converter (osk-particles --shader-bakes)
 * makes one picture for each such shader: OSK_EFSH_BAKE_AGES moments of OSK_EFSH_BAKE_VARIANTS particles, each a square; the engine
 * (fx/body_emit.c) draws them with the plain program, at a fraction of the work. Both use the rules below. C11 and C++. */
#ifndef OSK_EFSH_BAKE_H
#define OSK_EFSH_BAKE_H

#include <stddef.h>
#include "hash.h"
#include "records_parity.h"
#include <osk/le_begin.h>

#define OSK_EFSH_BAKE_GRID 8u /* squares a side */
#define OSK_EFSH_BAKE_TILE 128u
#define OSK_EFSH_BAKE_VARIANTS 4u
#define OSK_EFSH_BAKE_AGES 16u /* squares of one variant, after each other */

/* What there is to see on each square, so that the engine draws no more than that and leaves out the least first: one table of all
 * pictures, sorted by key. */
#define OSK_EFSH_BAKE_TABLE "textures/osk/efsh/table"
typedef struct OskEfshSquares {
    u64 key;                                            /* osk_efsh_bake_key */
    u8 half[OSK_EFSH_BAKE_GRID * OSK_EFSH_BAKE_GRID];  /* from its middle to the farthest pixel that shows, 255 = all of it, 0 = nothing does */
    u8 cover[OSK_EFSH_BAKE_GRID * OSK_EFSH_BAKE_GRID]; /* mean alpha within that */
} OskEfshSquares; /* 136 B */

static inline u32 osk_efsh_grid(const OskRecEfshData *d) {
    const u32 n = (d->tex_count_u ? d->tex_count_u : 1u) * (d->tex_count_v ? d->tex_count_v : 1u);
    return n < 256u ? n : 256u;
}
/* A particle's colour and alpha x (0..1) through its life. */
static inline void osk_efsh_rgba(const OskRecEfshData *d, f32 x, f32 rgba[4]) {
    const f32 tc[3] = {d->particle_color_time[0], d->particle_color_time[1], d->particle_color_time[2]}, al[3] = {d->particle_alpha[0], d->particle_alpha[1], d->particle_alpha[2]};
    int a = 0, b = 0;
    f32 k = 0.f;
    if (x < tc[0]) rgba[3] = al[0] * (x / tc[0]);
    else if (x < tc[1]) a = 0, b = 1, k = (x - tc[0]) / (tc[1] - tc[0]), rgba[3] = al[0] + (al[1] - al[0]) * k;
    else if (x < tc[2]) a = 1, b = 2, k = (x - tc[1]) / (tc[2] - tc[1]), rgba[3] = al[1] + (al[2] - al[1]) * k;
    else a = b = 2, rgba[3] = tc[2] < 1.f ? al[2] * (1.f - (x - tc[2]) / (1.f - tc[2])) : al[2];
    for (int c = 0; c < 3; c++)
        rgba[c] = ((f32)d->particle_color[a][c] + ((f32)d->particle_color[b][c] - (f32)d->particle_color[a][c]) * k) * (1.f / 255.f);
}
/* Which picture of the texture it shows. */
static inline u32 osk_efsh_frame(const OskRecEfshData *d, u32 frame0, u32 frames, u32 loop, f32 x) {
    if (!(d->flags & OSK_EFSH_F_PARTICLE_ANIMATED)) return frame0;
    const u32 n = osk_efsh_grid(d), last = d->anim_end_frame && d->anim_end_frame < n ? d->anim_end_frame : n - 1u;
    if (loop > last) loop = last;
    u32 f = frame0 + (u32)((f32)frames * x);
    if (f > last) f = loop + (f - last - 1u) % (last - loop + 1u);
    return f;
}
/* The frame of square (variant, age). */
static inline u32 osk_efsh_bake_frame(const OskRecEfshData *d, u32 variant, f32 x) {
    const u32 n = osk_efsh_grid(d);
    if (!(d->flags & OSK_EFSH_F_PARTICLE_ANIMATED)) return variant % n;
    const u32 last = d->anim_end_frame && d->anim_end_frame < n ? d->anim_end_frame : n - 1u;
    const u32 f0 = d->anim_start_frame + variant * d->anim_start_frame_var / (OSK_EFSH_BAKE_VARIANTS - 1u);
    return osk_efsh_frame(d, f0 < last ? f0 : last, d->anim_frame_count + variant * d->anim_frame_count_var / (OSK_EFSH_BAKE_VARIANTS - 1u), d->anim_loop_start, x);
}
/* The key of its picture, 0 = it needs none. Shaders that look the same share one. */
static inline u64 osk_efsh_bake_key(const OskRecEfsh *e) {
    const OskRecEfshData *d = &e->d;
    if (!(d->flags & (OSK_EFSH_F_PARTICLE_GRAY_COLOR | OSK_EFSH_F_PARTICLE_GRAY_ALPHA)) || d->flags & OSK_EFSH_F_NO_PARTICLES ||
        !e->texture_key[OSK_EFSH_TEX_PARTICLE] || !e->texture_key[OSK_EFSH_TEX_PARTICLE_PALETTE] || d->lifetime <= 0.f ||
        (d->birth_full_count <= 0.f && d->birth_persistent_count <= 0.f) || d->particle_dst_blend == 2u) /* (what only adds light is drawn fewer and denser, or not at all) */
        return 0;
    const u32 w[11] = {d->tex_count_u, d->tex_count_v, d->anim_start_frame, d->anim_start_frame_var, d->anim_end_frame, d->anim_loop_start, d->anim_frame_count,
                       d->anim_frame_count_var, d->flags & (OSK_EFSH_F_PARTICLE_GRAY_COLOR | OSK_EFSH_F_PARTICLE_GRAY_ALPHA | OSK_EFSH_F_PARTICLE_ANIMATED),
                       d->particle_dst_blend, 1u /* the rules' version */};
    u64 h = osk_fnv1a64(e->texture_key + OSK_EFSH_TEX_PARTICLE, 8, OSK_FNV64_OFFSET);
    h = osk_fnv1a64(e->texture_key + OSK_EFSH_TEX_PARTICLE_PALETTE, 8, h);
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    for (u32 i = 0; i < 11; i++) { /* the bytes as the converter has them */
        const u8 b[4] = {(u8)w[i], (u8)(w[i] >> 8), (u8)(w[i] >> 16), (u8)(w[i] >> 24)};
        h = osk_fnv1a64(b, 4, h);
    }
#else
    h = osk_fnv1a64(w, sizeof w, h);
#endif
    h = osk_fnv1a64(d->particle_color, sizeof d->particle_color, h);
    h = osk_fnv1a64(d->particle_alpha, sizeof d->particle_alpha, h);
    h = osk_fnv1a64(d->particle_color_time, sizeof d->particle_color_time, h);
    h = osk_fnv1a64((const u8 *)d + offsetof(OskRecEfshData, color_scale), 4, h);
    return osk_synth_key(OSK_FOURCC('E', 'F', 'B', 'K'), (u32)h, (u32)(h >> 32), 0u);
}
#include <osk/le_end.h>
#endif
