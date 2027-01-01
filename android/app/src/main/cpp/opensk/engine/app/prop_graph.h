/* The behaviour graph of a placed thing whose clips are those of its NIF (doors.osk 'PGRF', osk/prop_clip_format.h): which
 * clip an event starts, from where it stands. Header only, no state: where a thing stands is the clip it was last seen in. */
#ifndef OSK_APP_PROP_GRAPH_H
#define OSK_APP_PROP_GRAPH_H

#include <string.h>
#include <strings.h>

#include <osk/prop_clip_format.h>

typedef struct PropGraph {
    const OskRecPropState *state; /* NULL = it has none */
    const OskLeU32 *all;               /* the same, as the u32 that `to` counts */
    u32 states, size;
    const char *pool;
    u32 pool_size;
} PropGraph;

/* list: 'PGRF' of the base. 0 = there is none, or it does not fit together. */
static inline int prop_graph_bind(PropGraph *g, const OskLeU32 *list, u32 size, const char *pool, u32 pool_size) {
    const u32 unit = (u32)(sizeof(OskRecPropState) / 4u);
    memset(g, 0, sizeof *g);
    if (!list || size < unit || !pool || !pool_size || pool[pool_size - 1u]) return 0;
    const OskRecPropState *s = (const OskRecPropState *)(const void *)list;
    const u32 n = s[0].to / unit; /* the ways of the first come right after the states */
    if (!n || s[0].to % unit || n * unit > size) return 0;
    for (u32 i = 0; i < n; i++) {
        if (s[i].clip >= pool_size || s[i].sound >= pool_size || s[i].to > size || s[i].to_count > (size - s[i].to) / 2u) return 0;
        const OskRecPropTo *t = (const OskRecPropTo *)(const void *)(list + s[i].to);
        for (u32 k = 0; k < s[i].to_count; k++) if (t[k].event >= pool_size || t[k].state >= n) return 0;
    }
    g->state = s, g->all = list, g->states = n, g->size = size, g->pool = pool, g->pool_size = pool_size;
    return 1;
}
/* Where `event` leads from state s, -1 = it is not heard there. */
static inline int prop_graph_next(const PropGraph *g, int s, const char *event) {
    if (s < 0) return -1;
    const OskRecPropTo *t = (const OskRecPropTo *)(const void *)(g->all + g->state[s].to);
    for (u32 k = 0; k < g->state[s].to_count; k++) if (!strcasecmp(g->pool + t[k].event, event)) return (int)t[k].state;
    return -1;
}
/* ... when its clip is over: "end", or the text that stands at the end of every clip. */
static inline int prop_graph_ended(const PropGraph *g, int s) {
    const int e = prop_graph_next(g, s, "end");
    return e >= 0 ? e : prop_graph_next(g, s, "lastFrame");
}
static inline int prop_graph_knows(const PropGraph *g, const char *event) {
    for (u32 i = 0; i < g->states; i++) if (prop_graph_next(g, (int)i, event) >= 0) return 1;
    return 0;
}
/* The state from which it hears `event` (NULL: any) when last seen in `clip` (NULL: nothing was played yet). Of several with
 * that clip the one that hears it; of machines side by side the one that hears it from its start. */
static inline int prop_graph_at(const PropGraph *g, const char *clip, const char *event) {
    int at = -1;
    for (int pass = 0; pass < 2; pass++)
        for (u32 i = 0; i < g->states; i++) {
            const int here = !pass ? clip && !strcasecmp(g->pool + g->state[i].clip, clip) : (g->state[i].flags & OSK_PROPS_START) != 0;
            if (!here) continue;
            if (event && prop_graph_next(g, (int)i, event) >= 0) return (int)i;
            if (at < 0) at = (int)i;
        }
    return at;
}
/* The state that word leads to: from its start, else from wherever it is heard (a trap's fire is told to stop where it burns). */
static inline int prop_graph_led(const PropGraph *g, const char *event) {
    int to = prop_graph_next(g, prop_graph_at(g, NULL, event), event);
    for (u32 i = 0; i < g->states && to < 0; i++) to = prop_graph_next(g, (int)i, event);
    return to;
}
/* Where it has come to when nobody touches it: of a save, whose thing was seen in `clip` (or was given that word: 1.0 wrote
 * the script's). -1 = not one of its clips. */
static inline int prop_graph_rest(const PropGraph *g, const char *clip) {
    int s = -1;
    for (u32 i = 0; i < g->states && s < 0; i++) if (!strcasecmp(g->pool + g->state[i].clip, clip)) s = (int)i;
    if (s < 0) s = prop_graph_next(g, prop_graph_at(g, NULL, clip), clip);
    for (u32 k = 0; s >= 0 && k < 16u; k++) {
        const int e = prop_graph_ended(g, s);
        if (e < 0 || e == s) break;
        s = e;
    }
    return s;
}
#endif
