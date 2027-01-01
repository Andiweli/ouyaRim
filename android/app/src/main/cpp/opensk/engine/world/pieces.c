/* See pieces.h. */
#include "world/pieces.h"

#include <math.h>
#include <string.h>

static void mul(const f32 a[12], const f32 b[12], f32 o[12]) {
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 4; j++)
            o[i * 4 + j] = a[i * 4] * b[j] + a[i * 4 + 1] * b[4 + j] + a[i * 4 + 2] * b[8 + j] + (j == 3 ? a[i * 4 + 3] : 0.f);
}

void osk_piece_at(const OskRecPieces *s, const OskLeU32 *data, u32 p, f32 t, f32 m[12]) {
    const OskRecPiece *q = (const OskRecPiece *)data + p;
    const OskLeS16 *key = (const OskLeS16 *)(data + s->count * 8u) + (size_t)p * s->keys * 8u;
    const f32 x = (t < 0.f ? 0.f : t > 1.f ? 1.f : t) * (f32)(s->keys - 1);
    u32 k = (u32)x;
    if (k > s->keys - 2) k = s->keys - 2;
    const f32 u = x - (f32)k;
    const OskLeS16 *a = key + k * 8u, *b = a + 8;
    f32 c[3], r[4], dot = 0.f, n = 0.f;
    for (int i = 0; i < 3; i++) c[i] = ((f32)a[i].v + (f32)(b[i].v - a[i].v) * u) * (1.f / 16.f);
    for (int i = 0; i < 4; i++) dot += (f32)a[4 + i].v * (f32)b[4 + i].v;
    for (int i = 0; i < 4; i++) r[i] = (f32)a[4 + i].v * (1.f - u) + (dot < 0.f ? -u : u) * (f32)b[4 + i].v, n += r[i] * r[i];
    n = n > 1e-9f ? 1.f / sqrtf(n) : 0.f;
    const f32 X = r[0] * n, Y = r[1] * n, Z = r[2] * n, W = r[3] * n;
    m[0] = 1.f - 2.f * (Y * Y + Z * Z), m[1] = 2.f * (X * Y - W * Z), m[2] = 2.f * (X * Z + W * Y);
    m[4] = 2.f * (X * Y + W * Z), m[5] = 1.f - 2.f * (X * X + Z * Z), m[6] = 2.f * (Y * Z - W * X);
    m[8] = 2.f * (X * Z - W * Y), m[9] = 2.f * (Y * Z + W * X), m[10] = 1.f - 2.f * (X * X + Y * Y);
    for (int i = 0; i < 3; i++) /* about its own centre */
        m[i * 4 + 3] = c[i] - m[i * 4] * q->sphere[0] - m[i * 4 + 1] * q->sphere[1] - m[i * 4 + 2] * q->sphere[2];
}

typedef struct Out {
    OskWorldDoor *d;
    u32 n, cap, form, base;
    const f32 *world;
    f32 scale;
    OskWorldDoor *cur;
} Out;

static void entry(Out *o, u8 slot, int hold) {
    o->cur = o->n < o->cap ? &o->d[o->n++] : NULL;
    if (!o->cur) return;
    o->cur->form_id = o->form;
    o->cur->base_form_id = o->base;
    o->cur->parts = 0;
    o->cur->wall = 1;
    o->cur->slot = slot;
    o->cur->hold = (u8)hold;
    o->cur->pad = 0;
}
static void part(Out *o, const u32 mesh[2], const f32 sphere[4], const f32 *at) {
    if (!o->cur || !(mesh[0] | mesh[1])) return;
    OskWorldDoorPart *q = &o->cur->part[o->cur->parts++];
    if (at) mul(o->world, at, q->world);
    else memcpy(q->world, o->world, sizeof q->world);
    for (int i = 0; i < 3; i++)
        q->sphere[i] = q->world[i * 4] * sphere[0] + q->world[i * 4 + 1] * sphere[1] + q->world[i * 4 + 2] * sphere[2] + q->world[i * 4 + 3];
    q->sphere[3] = sphere[3] * o->scale;
    q->mesh = (u64)mesh[1] << 32 | mesh[0];
}

enum { SLOT_BEFORE = 0, SLOT_AFTER = 1, SLOT_STILL = 2, SLOT_PIECES = 3 };

u32 osk_pieces_draw(const OskRecPieces *s, const OskLeU32 *data, f32 t, int near, u32 form, u32 base, const f32 world[12], f32 scale,
                    OskWorldDoor *out, u32 cap) {
    Out o = {out, 0, cap, form, base, world, scale, NULL};
    if (!s->count || s->keys < 2 || !data) return 0;
    if (t <= 0.f) entry(&o, SLOT_BEFORE, 0), part(&o, OSK_U2(s->before), OSK_F4(s->before_sphere), NULL);
    if (t >= 1.f || near) entry(&o, SLOT_AFTER, t < 1.f), part(&o, OSK_U2(s->after), OSK_F4(s->after_sphere), NULL);
    if (t >= 1.f || (t <= 0.f && !near)) return o.n;
    const int hold = t <= 0.f;
    if (s->during[0] | s->during[1]) entry(&o, SLOT_STILL, hold), part(&o, OSK_U2(s->during), OSK_F4(s->during_sphere), NULL);
    const OskRecPiece *q = (const OskRecPiece *)data;
    for (u32 p = 0; p < s->count; p++) {
        f32 m[12];
        if (p % OSK_WORLD_DOOR_PARTS == 0) entry(&o, (u8)(SLOT_PIECES + p / OSK_WORLD_DOOR_PARTS), hold);
        osk_piece_at(s, data, p, t, m);
        part(&o, OSK_U2(q[p].mesh), OSK_F4(q[p].sphere), m);
        if (o.cur && o.cur->parts && (t < q[p].on || t >= q[p].off)) o.cur->part[o.cur->parts - 1].sphere[3] = -1.f; /* not seen: the place in the entry stays */
    }
    return o.n;
}
