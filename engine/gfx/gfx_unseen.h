/* What stands behind something else, by the graphics chip's own word (its visibility test: pixels that passed the depth test, per
 * number). For things that are many, far and soft at their edges, the cloud banks: their vertices cost the same whether a mountain
 * stands before them or not (230 of them, 1.3 ms, hardly one in sight on the road to Riverwood).
 * One that had no pixel in two tests in a row is left out and only asked about every OSK_UNSEEN_EVERY frames, and every
 * OSK_UNSEEN_REST once OSK_UNSEEN_SETTLED tests found nothing (190 were asked about on that road, 48 a frame), all but transparent;
 * an answer is known some three frames later, and then it comes in over OSK_UNSEEN_FULL frames. No answers: everything is drawn.
 * Pure logic, one thread. */
#ifndef OSK_GFX_UNSEEN_H
#define OSK_GFX_UNSEEN_H

#include <string.h>

#include <osk/types.h>

#define OSK_UNSEEN_IDS 1024u  /* things with a number; the last one is what is always in sight */
#define OSK_UNSEEN_SURE (OSK_UNSEEN_IDS - 1u)
#define OSK_UNSEEN_SLOTS 4u   /* frames whose answers are out */
#define OSK_UNSEEN_CORES 4u   /* the chip's cores count for themselves */
#define OSK_UNSEEN_EVERY 4u
#define OSK_UNSEEN_REST 16u
#define OSK_UNSEEN_SETTLED 6u
#define OSK_UNSEEN_FULL 8u
#define OSK_UNSEEN_AWAY 8u    /* frames out of the view: it starts anew */

typedef struct OskUnseen {
    struct { const void *key; u32 last; u8 none, shown; } one[OSK_UNSEEN_IDS];
    u32 asked[OSK_UNSEEN_SLOTS][OSK_UNSEEN_IDS / 32u];
    u32 read;   /* the last frame whose answers were taken */
    u32 hidden; /* left out this frame */
    int blind;  /* no answers: draw everything */
} OskUnseen;

/* A frame starts: its numbers are free again (the caller clears their counts). */
static inline void osk_unseen_begin(OskUnseen *u, u32 frame) {
    memset(u->asked[frame % OSK_UNSEEN_SLOTS], 0, sizeof u->asked[0]);
    u->hidden = 0;
}

/* How much of it to draw in this frame, 0 = nothing .. OSK_UNSEEN_FULL. key: what has this number now. fresh: it may come into the
 * picture by a turn of the view, so what was behind something a moment ago says nothing. */
static inline u32 osk_unseen_ask(OskUnseen *u, u32 id, const void *key, u32 frame, int fresh) {
    if (id >= OSK_UNSEEN_SURE) return OSK_UNSEEN_FULL;
    if (u->one[id].key != key || frame - u->one[id].last > OSK_UNSEEN_AWAY || fresh || u->blind)
        u->one[id].key = key, u->one[id].none = 0, u->one[id].shown = OSK_UNSEEN_FULL;
    u->one[id].last = frame;
    if (u->one[id].none >= 2u) {
        u->one[id].shown = 0;
        if ((frame + id) % (u->one[id].none < OSK_UNSEEN_SETTLED ? OSK_UNSEEN_EVERY : OSK_UNSEEN_REST)) { u->hidden++; return 0; }
    } else if (u->one[id].shown < OSK_UNSEEN_FULL) {
        u->one[id].shown++;
    }
    u->asked[frame % OSK_UNSEEN_SLOTS][id >> 5] |= 1u << (id & 31u);
    return u->one[id].shown ? u->one[id].shown : 1u;
}

/* The answers of a finished frame: count[core * stride + id], anything but 0 = it had pixels. */
static inline void osk_unseen_answer(OskUnseen *u, u32 frame, const volatile u32 *count, u32 stride) {
    const u32 *a = u->asked[frame % OSK_UNSEEN_SLOTS];
    u32 any = 0;
    for (u32 c = 0; c < OSK_UNSEEN_CORES; c++) any |= count[c * stride + OSK_UNSEEN_SURE];
    u->read = frame;
    u->blind = !any;
    if (!any) return;
    for (u32 w = 0; w < OSK_UNSEEN_IDS / 32u; w++)
        for (u32 m = a[w]; m; m &= m - 1u) {
            const u32 id = w * 32u + (u32)__builtin_ctz(m);
            any = 0;
            for (u32 c = 0; c < OSK_UNSEEN_CORES; c++) any |= count[c * stride + id];
            u->one[id].none = any ? 0u : u->one[id].none < OSK_UNSEEN_SETTLED ? (u8)(u->one[id].none + 1u) : OSK_UNSEEN_SETTLED;
        }
}
#endif
