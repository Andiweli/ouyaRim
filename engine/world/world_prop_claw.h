/* The claw in the keyhole of a claw door (asset/claw_door.h): it comes from before the door, is in the lock after 1.4 s, both go
 * in deeper, turn there and come back, and then it is gone: the door goes down without it. The ways are those of the
 * original's Keyhole01.hkx (bones Keyhole and DragonClaw01); it is seen from the start of the turn until 3.3 s. */
#ifndef OSK_WORLD_PROP_CLAW_H
#define OSK_WORLD_PROP_CLAW_H

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include <osk/world_prop.h>

#include "asset/claw_door.h"

#define OSK_CLAW_GONE 3.3f
typedef struct OskClawKey { f32 t, turn, in, claw; } OskClawKey; /* degrees of both from rest; units along x of both, and of the claw to its place in the lock */
static const OskClawKey kOskClawKey[] = {
    {0.f, 0.f, 0.f, -17.26f}, {.4f, 0.f, 0.f, -17.1f}, {.6f, 0.f, 0.f, -15.67f}, {.7f, 0.f, 0.f, -13.93f}, {.8f, 0.f, 0.f, -11.8f}, {.9f, 0.f, 0.f, -9.44f},
    {1.f, 0.f, 0.f, -7.02f}, {1.1f, 0.f, 0.f, -4.72f}, {1.2f, 0.f, 0.f, -2.7f}, {1.3f, 0.f, 0.f, -1.13f}, {1.433f, 0.f, 0.f, 0.f}, {1.833f, 0.f, 0.f, 0.f},
    {1.9f, 0.f, 1.82f, 0.f}, {1.967f, 0.f, 4.64f, 0.f}, {2.f, 0.f, 5.18f, 0.f}, {2.2f, 0.f, 5.18f, 0.f}, {2.3f, 1.93f, 5.18f, 0.f}, {2.4f, 5.91f, 5.18f, 0.f},
    {2.5f, 8.67f, 5.18f, 0.f}, {2.667f, 9.37f, 5.18f, 0.f}, {2.733f, 10.94f, 5.18f, 0.f}, {2.8f, 15.82f, 5.02f, 0.f}, {2.9f, 4.23f, 4.71f, 0.f}, {3.f, -5.06f, 4.71f, 0.f},
    {3.1f, -10.55f, 4.71f, 0.f}, {3.2f, -12.82f, 4.71f, 0.f}, {3.267f, -12.89f, 3.36f, 0.f}, {3.3f, -12.57f, .85f, 0.f}, {3.333f, -12.05f, -.51f, 0.f}, {3.433f, -9.62f, -.45f, 0.f},
    {3.533f, -6.45f, -.33f, 0.f}, {3.633f, -3.34f, -.18f, 0.f}, {3.733f, -1.04f, -.05f, 0.f}, {3.833f, -.21f, 0.f, 0.f}, {4.033f, .1f, 0.f, 0.f}, {4.5f, 0.f, 0.f, 0.f}};
/* the claw's place in the lock from where it lies in the model: 19.23 before it, a little to the side and below */
static const f32 kOskClawIn[3] = {19.23f, -.53f, 1.9f};

static inline void osk_claw_pose(const OskClawKey *c, int claw, OskPropKey *k) {
    const f32 w = c->turn * .01745329252f, s = sinf(w), o = cosf(w), z = 84.881f; /* about the x axis at this height */
    memset(k, 0, sizeof *k);
    k->t = c->t, k->scale = 1.f, k->rot[0] = sinf(.5f * w), k->rot[3] = cosf(.5f * w);
    k->pos[0] = c->in, k->pos[1] = s * z, k->pos[2] = z - o * z;
    if (!claw) return;
    k->pos[0] += kOskClawIn[0] + c->claw;
    k->pos[1] += o * kOskClawIn[1] - s * kOskClawIn[2], k->pos[2] += s * kOskClawIn[1] + o * kOskClawIn[2];
}
/* `own` (malloc'ed, from osk_prop_havok_build: one track that moves the whole) of the graph `project`: for a claw door's keyhole
 * the lock and the claw each go their way. Everything else, and what there is no memory for, stays as it is. */
static inline void *osk_prop_claw(void *own, u32 *n, const char *project) {
    static const char word[] = "puzzledoor/puzzledoorkeyhole";
    const char *at = own && project ? strstr(project, word) : NULL;
    const char *dot = at ? strchr(at, '.') : NULL;
    if (!dot || dot - at > 60) return own;
    char path[128];
    int claw;
    snprintf(path, sizeof path, "meshes/dungeons/nordic/doors/animated/%.*s.nif", (int)(dot - at), at);
    const u64 door = osk_path_key(path);
    if (osk_claw_door(door, &claw) != door) return own;
    const OskPropAnimHeader *g = (const OskPropAnimHeader *)own;
    const u8 *a = (const u8 *)own;
    const OskPropSeq *gs = (const OskPropSeq *)(const void *)(a + g->seq_offset);
    const OskPropTrack *gt = (const OskPropTrack *)(const void *)(a + g->track_offset);
    const OskPropKey *gk = (const OskPropKey *)(const void *)(a + g->key_offset);
    const u32 turns = (u32)(sizeof kOskClawKey / sizeof *kOskClawKey);
    OskPropAnimHeader o = *g;
    o.track_count = g->seq_count * 2u, o.key_count = g->key_count + g->seq_count * (2u * turns + 2u); /* (room for the most) */
    o.key_offset = o.track_offset + o.track_count * (u32)sizeof(OskPropTrack);
    o.text_offset = o.key_offset + o.key_count * (u32)sizeof(OskPropKey);
    o.names_offset = o.text_offset + o.text_count * (u32)sizeof(OskPropTextKey);
    o.total_size = o.names_offset + o.names_size;
    u8 *m = (u8 *)calloc(1, o.total_size);
    if (!m) return own;
    memcpy(m, &o, sizeof o);
    memcpy(m + o.text_offset, a + g->text_offset, g->text_count * sizeof(OskPropTextKey));
    memcpy(m + o.names_offset, a + g->names_offset, g->names_size);
    OskPropKey *kk = (OskPropKey *)(void *)(m + o.key_offset);
    u32 keys = 0;
    for (u32 i = 0; i < g->seq_count; i++) {
        OskPropSeq *s = (OskPropSeq *)(void *)(m + o.seq_offset) + i;
        OskPropTrack *t = (OskPropTrack *)(void *)(m + o.track_offset) + i * 2u;
        const OskPropTrack *from = &gt[gs[i].track_first];
        const int turn = !strcasecmp((const char *)a + g->names_offset + gs[i].name, "Trigger01");
        *s = gs[i], s->track_first = i * 2u, s->track_count = 2;
        for (u32 k = 0; k < 2; k++) {
            const u64 mesh = k ? osk_claw_key(door) : door;
            t[k].mesh[0] = (u32)mesh, t[k].mesh[1] = (u32)(mesh >> 32);
            t[k].sphere[0] = k ? -38.f : -2.f, t[k].sphere[2] = k ? 82.f : 85.f, t[k].sphere[3] = 26.f;
            t[k].flags = k ? OSK_PROP_TRACK_PASSABLE : from->flags;
            t[k].key_first = keys;
            for (u32 j = 0; turn && j < turns; j++) {
                if (k && kOskClawKey[j].t > OSK_CLAW_GONE + .001f) break;
                osk_claw_pose(&kOskClawKey[j], (int)k, &kk[keys++]);
            }
            for (u32 j = 0; !turn && !k && j < from->key_count; j++) kk[keys++] = gk[from->key_first + j];
            if (k) { /* gone */
                if (turn) kk[keys] = kk[keys - 1u];
                else kk[keys].rot[3] = 1.f;
                kk[keys++].scale = 0.f;
            }
            t[k].key_count = keys - t[k].key_first;
        }
    }
    free(own);
    *n = o.total_size;
    return m;
}

#endif /* OSK_WORLD_PROP_CLAW_H */
