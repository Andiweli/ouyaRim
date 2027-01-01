/* The NIF animations of doors.osk ('PCLP' / 'PCLS', osk/prop_clip_format.h) as OSPA payloads (osk/world_prop.h), which is
 * what engine/world animates placed things with. Header only, no state: app.c keeps what it builds, tests build their own.
 *
 * What is drawn. A clip moves nodes; the meshes of single nodes ("parts") are in the paks only for models with a 'DRAN' row
 * (doors, gates, bridges, chains). So:
 *   - everything hangs on one node (OSK_PROPN_WHOLE): the reference moves as a whole;
 *   - a DRAN row: its parts, each with the keys of its node. A part has no name: it is the node whose keys it has
 *     in the clip the row was made of ("Open", for a gate that falls "Down");
 *   - a PNOD row (chests, drawers): its parts, each by the name of its node; a clip whose light changes has its own
 *     (OSK_PROP_TRACK_LIT);
 *   - else one node which is what the model is by its kind (the planks of a drawbridge, not its chains) moves the whole;
 *   - else nothing is seen to move (the drawer of a cupboard is no mesh of its own): the clip still takes its time and has
 *     its events. */
#ifndef OSK_APP_PROP_CLIPS_H
#define OSK_APP_PROP_CLIPS_H

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include <osk/prop_clip_format.h>
#include <osk/records_door.h>
#include <osk/world_prop.h>

#include "world/prop_clip.h"

typedef struct PropClipSrc {
    const OskRecPropModel *model;
    const OskLeU32 *lists;           /* 'PCLP': all of them */
    u32 list_count;
    const char *pool;           /* 'PCLS' */
    u32 pool_size;
    const OskRecDoorAnim *door; /* the base's 'DRAN' row or NULL, with its keys */
    const f32 (*door_key)[OSK_DOOR_KEYS][7];
    const OskRecPropPart *part; /* 'PNOD': the nodes with a mesh of their own, last what stands still; or NULL */
    u32 parts;
    int passable;               /* a door: people walk through its leaf while it is not shut */
    int cls;                    /* OSK_PROP_* of the model (osk_prop_class_of), AUTO = not known */
} PropClipSrc;

#define PROP_CLIP_SEQS 64u

static inline const void *prop_clip_list(const PropClipSrc *s, u32 first, u32 count, size_t size) {
    return count && (u64)first + (u64)count * (size / 4u) <= s->list_count ? s->lists + first : NULL;
}
static inline const char *prop_clip_str(const PropClipSrc *s, u32 off) {
    return off < s->pool_size && memchr(s->pool + off, 0, s->pool_size - off) ? s->pool + off : "";
}
static inline int prop_clip_near(const f32 *a, const f32 *b) { /* the same place, the same turn */
    for (int i = 0; i < 3; i++) if (!(fabsf(a[i] - b[i]) < 0.05f)) return 0;
    const f32 d = a[3] * b[3] + a[4] * b[4] + a[5] * b[5] + a[6] * b[6];
    return fabsf(d) > 0.9999f;
}
static inline f32 prop_clip_off(const f32 *a, const f32 *b) { /* how far apart: units, and a turn as at 100 units */
    const f32 d = fabsf(a[3] * b[3] + a[4] * b[4] + a[5] * b[5] + a[6] * b[6]);
    return fabsf(a[0] - b[0]) + fabsf(a[1] - b[1]) + fabsf(a[2] - b[2]) + (d < 1.f ? 200.f * acosf(d) : 0.f);
}
static inline const OskRecPropClip *prop_clip_named(const OskRecPropClip *c, u32 n, const PropClipSrc *s, const char *name) {
    for (u32 i = 0; i < n; i++) if (!strcasecmp(prop_clip_str(s, c[i].name), name)) return &c[i];
    return NULL;
}
static inline const OskRecPropNode *prop_clip_node(const PropClipSrc *s, const OskRecPropClip *c, const char *name) {
    const OskRecPropNode *n = (const OskRecPropNode *)prop_clip_list(s, c->nodes, c->node_count, sizeof *n);
    for (u32 i = 0; n && i < c->node_count; i++) if (!strcmp(prop_clip_str(s, n[i].name), name)) return &n[i];
    return NULL;
}
/* Which node of the clip each part of the DRAN row is (back: the row has the clip's keys backwards). 0 = not all of them
 * were found. */
static inline int prop_clip_parts(const PropClipSrc *s, const OskRecPropClip *open, int back, const char *node[OSK_DOOR_PARTS]) {
    const OskRecPropNode *n = (const OskRecPropNode *)prop_clip_list(s, open->nodes, open->node_count, sizeof *n);
    u32 used[8] = {0};
    for (u32 p = 0; p < s->door->parts; p++) {
        /* it begins and ends where the part does; of several, the one that goes the part's way (a gear and the gate it lifts) */
        f32 best = 1e9f;
        u32 at = 0;
        node[p] = NULL;
        for (u32 i = 0; n && i < open->node_count && i < 256u; i++) {
            const f32(*d)[7] = s->door_key[p];
            f32 k[OSK_PROP_KEYS][7];
            osk_le32_copy(k, n[i].key, sizeof k);
            f32 off = 0.f;
            if (used[i >> 5] >> (i & 31u) & 1u || !prop_clip_near(k[0], d[back ? OSK_DOOR_KEYS - 1u : 0]) ||
                !prop_clip_near(k[OSK_PROP_KEYS - 1u], d[back ? 0 : OSK_DOOR_KEYS - 1u]))
                continue;
            for (u32 j = 1; j + 1u < OSK_PROP_KEYS; j++) off += prop_clip_off(k[j], d[back ? OSK_DOOR_KEYS - 1u - j : j]);
            if (off < best) best = off, at = i, node[p] = prop_clip_str(s, n[i].name);
        }
        /* (a row made up for a model without an opening: there and back is not where it goes) */
        if (!node[p] || (best > 50.f && prop_clip_near(s->door_key[p][0], s->door_key[p][OSK_DOOR_KEYS - 1]))) return 0;
        used[at >> 5] |= 1u << (at & 31u);
    }
    return 1;
}
/* What the model is: its behaviour file says so ("ruinspuzzlepillar01.hkx"), or a part of it that is a bridge. */
static inline int prop_clip_class(const PropClipSrc *s) {
    const char *path = s->model ? prop_clip_str(s, s->model->behavior) : "", *file = strrchr(path, '/');
    const int cls = osk_prop_class_of(file ? file + 1 : path);
    const OskRecPropClip *c = s->model && !cls ? (const OskRecPropClip *)prop_clip_list(s, s->model->clips, s->model->clip_count, sizeof *c) : NULL;
    for (u32 q = 0; c && q < s->model->clip_count; q++) {
        const OskRecPropNode *n = (const OskRecPropNode *)prop_clip_list(s, c[q].nodes, c[q].node_count, sizeof *n);
        for (u32 i = 0; n && i < c[q].node_count; i++)
            if (osk_prop_class_of(prop_clip_str(s, n[i].name)) == OSK_PROP_BRIDGE) return OSK_PROP_BRIDGE;
    }
    return cls;
}
/* The node that moves the model as a whole in this clip, NULL = none. */
static inline const OskRecPropNode *prop_clip_whole(const PropClipSrc *s, const OskRecPropClip *c) {
    static const char *const not_it[] = {"chain", "gear", "lever", "lock", "mechanism", "handle", "wheel", NULL};
    const OskRecPropNode *n = (const OskRecPropNode *)prop_clip_list(s, c->nodes, c->node_count, sizeof *n), *best = NULL;
    for (u32 i = 0; n && i < c->node_count; i++) if (n[i].flags & OSK_PROPN_WHOLE) return &n[i];
    for (u32 i = 0; n && i < c->node_count && !best; i++) {
        const char *name = prop_clip_str(s, n[i].name);
        char low[64];
        u32 k = 0;
        for (; name[k] && k < sizeof low - 1u; k++) low[k] = (char)(name[k] >= 'A' && name[k] <= 'Z' ? name[k] + 32 : name[k]);
        low[k] = 0;
        int no = (n[i].flags & OSK_PROPN_STILL) || s->cls == OSK_PROP_AUTO || osk_prop_class_of(low) != s->cls;
        for (u32 w = 0; not_it[w] && s->cls != OSK_PROP_LEVER; w++) no |= strstr(low, not_it[w]) != NULL;
        if (!no) best = &n[i];
    }
    return best;
}
/* Text keys worth an event: not "start", "end", "lastFrame", exporter settings. len = without the line's end. */
static inline int prop_clip_text(const char *t, u32 *len) {
    u32 n = (u32)strlen(t);
    while (n && (u8)t[n - 1u] <= ' ') n--;
    *len = n;
    if (!n || t[0] == ' ' || t[0] == '-') return 0;
    return !((n == 5 && !strncasecmp(t, "start", n)) || (n == 3 && !strncasecmp(t, "end", n)) || (n == 9 && !strncasecmp(t, "lastFrame", n)));
}

/* The parts of a clip: its own, whose light it holds, else those of all clips; NULL = the model is not in parts. */
static inline const OskRecPropPart *prop_clip_own(const PropClipSrc *s, const char *clip, u32 *n) {
    u32 at = 0;
    *n = 0;
    for (u32 pass = 0; s->part && pass < 2u && !*n; pass++)
        for (u32 i = 0; i < s->parts; i++) {
            if (pass ? s->part[i].clip != 0 : !s->part[i].clip || strcmp(prop_clip_str(s, s->part[i].clip), clip)) continue;
            if (!*n) at = i;
            ++*n;
        }
    return *n && *n <= OSK_PROP_TRACKS ? s->part + at : (*n = 0, (const OskRecPropPart *)NULL);
}
/* The OSPA payload of a base. Returns its size; 0 = the row has no clips in the NIF, or does not fit together (then
 * osk_prop_anim_from_door, or parametric motion). mem NULL: only the size. mem is 4-aligned. */
static inline u32 prop_clip_build(const PropClipSrc *s, void *mem, u32 cap) {
    const OskRecPropClip *c = s->model ? (const OskRecPropClip *)prop_clip_list(s, s->model->clips, s->model->clip_count, sizeof *c) : NULL;
    if (!c) return 0;
    const u32 nc = s->model->clip_count < PROP_CLIP_SEQS ? s->model->clip_count : PROP_CLIP_SEQS;
    /* what moves: the parts of the DRAN row, else the whole */
    const char *node[OSK_DOOR_PARTS];
    u32 np = 0, frame = 0;
    if (s->door && s->door->parts && s->door->parts <= OSK_DOOR_PARTS && s->door_key) {
        const OskRecPropClip *open = prop_clip_named(c, nc, s, "Open");
        const int back = (s->door->flags & OSK_DOORF_REVERSED) != 0;
        int found = open && prop_clip_parts(s, open, back, node);
        for (u32 q = 0; !found && q < nc * 2u; q++) found = prop_clip_parts(s, &c[q >> 1], (int)(q & 1u) != back, node);
        if (!found) return 0;
        np = s->door->parts;
        frame = s->door->frame_sphere[3] > 0.f && (s->door->frame[0] | s->door->frame[1]);
    }
    const int row = np != 0;
    if (!row) frame = 0;
    u32 keys = 0, texts = 0, names = 1, tracks = 0; /* names[0] = "" */
    for (int write = 0; write < 2; write++) {
        OskPropAnimHeader h;
        memset(&h, 0, sizeof h);
        h.magic = OSK_PROP_ANIM_MAGIC, h.version = OSK_PROP_ANIM_VERSION;
        h.seq_count = nc, h.track_count = tracks, h.key_count = keys, h.text_count = texts;
        h.names_size = (names + 3u) & ~3u;
        h.seq_offset = (u32)sizeof h;
        h.track_offset = h.seq_offset + h.seq_count * (u32)sizeof(OskPropSeq);
        h.key_offset = h.track_offset + h.track_count * (u32)sizeof(OskPropTrack);
        h.text_offset = h.key_offset + h.key_count * (u32)sizeof(OskPropKey);
        h.names_offset = h.text_offset + h.text_count * (u32)sizeof(OskPropTextKey);
        h.total_size = h.names_offset + h.names_size;
        u8 *b = write ? (u8 *)mem : NULL;
        if (write) {
            if (!mem) return h.total_size;
            if (cap < h.total_size) return 0;
            memset(b, 0, h.total_size);
            memcpy(b, &h, sizeof h);
        }
        OskPropSeq *sq = write ? (OskPropSeq *)(void *)(b + h.seq_offset) : NULL;
        OskPropTrack *tr = write ? (OskPropTrack *)(void *)(b + h.track_offset) : NULL;
        OskPropKey *kk = write ? (OskPropKey *)(void *)(b + h.key_offset) : NULL;
        OskPropTextKey *tk = write ? (OskPropTextKey *)(void *)(b + h.text_offset) : NULL;
        char *nm = write ? (char *)(b + h.names_offset) : NULL;
        keys = texts = tracks = 0, names = 1;
        for (u32 q = 0; q < nc; q++) {
            const f32 rate = c[q].frequency > 0.f ? 1.f / c[q].frequency : 1.f, len = c[q].seconds > 0.f ? c[q].seconds * rate : 0.f;
            const char *name = prop_clip_str(s, c[q].name);
            const u32 nl = (u32)strlen(name), first = tracks;
            u32 parts = 0;
            const OskRecPropPart *part = row ? NULL : prop_clip_own(s, name, &parts);
            const u32 nt = row ? np + frame : part ? parts : 1u;
            if (write) {
                memcpy(nm + names, name, nl);
                sq[q].name = names, sq[q].duration = len;
                /* (two lids have an "Open" that says it loops: what opens stays open) */
                sq[q].flags = c[q].cycle == OSK_PROPC_LOOP && strcasecmp(name, "Open") && strcasecmp(name, "Close") ? OSK_PROP_SEQ_LOOP : 0;
                sq[q].track_count = (u16)nt, sq[q].track_first = first, sq[q].text_first = texts;
            }
            names += nl + 1u;
            for (u32 p = 0; p < nt; p++) {
                const OskRecPropNode *n = part ? (part[p].name ? prop_clip_node(s, &c[q], prop_clip_str(s, part[p].name)) : NULL)
                                          : !row ? prop_clip_whole(s, &c[q]) : p < np ? prop_clip_node(s, &c[q], node[p]) : NULL;
                const int moves = n && (!(n->flags & OSK_PROPN_STILL) || n->flags & OSK_PROPN_VISIBILITY);
                if (write) {
                    OskPropTrack *t = &tr[first + p];
                    if (part) {
                        memcpy(t->mesh, part[p].mesh, sizeof t->mesh);
                        memcpy(t->sphere, part[p].sphere, sizeof t->sphere);
                    } else if (row) {
                        memcpy(t->mesh, p < np ? s->door->part[p].mesh : s->door->frame, sizeof t->mesh);
                        memcpy(t->sphere, p < np ? s->door->part[p].sphere : s->door->frame_sphere, sizeof t->sphere);
                    }
                    t->flags = (s->passable && (part ? part[p].name != 0 : p < (row ? np : 1u)) ? OSK_PROP_TRACK_PASSABLE : 0) | (part && part[p].clip ? OSK_PROP_TRACK_LIT : 0);
                    t->key_first = moves ? keys : 0, t->key_count = moves ? OSK_PROP_KEYS : 0;
                }
                if (!moves) continue;
                for (u32 k = 0; k < OSK_PROP_KEYS; k++, keys++) {
                    if (!write) continue;
                    const f32 when = len * (f32)(n->flags >> OSK_PROPN_WHEN) / 65535.f; /* it comes or goes: a key there, or the next one of its way */
                    kk[keys].t = len * (f32)k / (f32)(OSK_PROP_KEYS - 1);
                    if (k && n->flags & OSK_PROPN_STILL && kk[keys].t < when) kk[keys].t = when;
                    const u32 shown = k + 1u < OSK_PROP_KEYS && (!k || kk[keys].t < when || !(n->flags >> OSK_PROPN_WHEN)) ? OSK_PROPN_SHOWN_FIRST : OSK_PROPN_SHOWN_LAST;
                    memcpy(kk[keys].pos, n->key[k], sizeof kk[keys].pos);
                    memcpy(kk[keys].rot, n->key[k] + 3, sizeof kk[keys].rot);
                    kk[keys].scale = n->flags & OSK_PROPN_VISIBILITY && !(n->flags & shown) ? 0.f : 1.f;
                }
            }
            tracks += nt;
            const OskRecPropText *x = (const OskRecPropText *)prop_clip_list(s, c[q].texts, c[q].text_count, sizeof *x);
            const u32 text0 = texts;
            for (u32 i = 0; x && i < c[q].text_count; i++) {
                const char *t = prop_clip_str(s, x[i].text);
                u32 tl;
                if (!prop_clip_text(t, &tl)) continue;
                if (write) {
                    f32 at = x[i].at * rate;
                    at = at > 0.f ? (at < len ? at : len) : 0.f;
                    if (texts > text0 && at < tk[texts - 1u].t) at = tk[texts - 1u].t;
                    memcpy(nm + names, t, tl);
                    tk[texts].t = at, tk[texts].name = names;
                    sq[q].text_count++;
                }
                texts++, names += tl + 1u;
            }
        }
        if (write) return h.total_size;
    }
    return 0;
}
#endif
