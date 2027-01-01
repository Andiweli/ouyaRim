/* What stands above each spot round the camera: rain and snow are not seen under it, but beyond it they fall on (issue #248).
 * A map of the world in squares of OSK_ROOF_CELL units, OSK_ROOF_N on a side, that wraps: a square keeps its place in the array
 * as long as the camera is near, and only new ones cost a ray from above. Header only, no state of its own. */
#ifndef OSK_ENV_ROOF_MAP_H
#define OSK_ENV_ROOF_MAP_H

#include <math.h>
#include <string.h>

#include <osk/types.h>

#define OSK_ROOF_N 64u           /* a power of two */
#define OSK_ROOF_CELL 48.f
#define OSK_ROOF_OPEN (-1.0e9f)  /* nothing above it */
#define OSK_ROOF_UP 4000.f       /* rays begin so far above the camera ... */
#define OSK_ROOF_DOWN 1500.f     /* ... and end so far below it */

typedef struct OskRoofMap {
    f32 top[OSK_ROOF_N * OSK_ROOF_N];    /* the height of the highest thing there, OSK_ROOF_OPEN = only sky or the ground */
    s16 at[OSK_ROOF_N * OSK_ROOF_N][2];  /* which square of the world that is */
    u8 known[OSK_ROOF_N * OSK_ROOF_N];
    u16 near_first[OSK_ROOF_N * OSK_ROOF_N]; /* the squares round the camera's by distance: x | y << 8 (0..63, 32 = its own) */
    s32 here[2];
    u32 next, made;
    u32 roofs;                           /* squares looked at so far that have something above the ground; 0 = nothing to hide */
} OskRoofMap;

/* The highest thing under (x, y, z), at most `down` below it; 0 = none, or only the ground. */
typedef int (*OskRoofRayFn)(void *user, const f32 from[3], f32 down, f32 *z);

static inline s32 osk_roof_square(f32 v) { return (s32)floorf(v * (1.f / OSK_ROOF_CELL)); }
static inline u32 osk_roof_slot(s32 x, s32 y) { return ((u32)y & (OSK_ROOF_N - 1u)) * OSK_ROOF_N + ((u32)x & (OSK_ROOF_N - 1u)); }

static inline void osk_roof_reset(OskRoofMap *m) {
    memset(m->known, 0, sizeof m->known);
    m->next = 0, m->roofs = 0;
    if (m->made) return;
    u32 n = 0;
    static u16 at_d2[2u * 32u * 32u + 2u]; /* counting sort by the squared distance */
    memset(at_d2, 0, sizeof at_d2);
    for (int pass = 0; pass < 2; pass++) {
        for (u32 i = 0; i < OSK_ROOF_N * OSK_ROOF_N; i++) {
            const s32 dx = (s32)(i % OSK_ROOF_N) - 32, dy = (s32)(i / OSK_ROOF_N) - 32;
            const u32 d = (u32)(dx * dx + dy * dy);
            if (!pass) at_d2[d + 1u]++;
            else m->near_first[at_d2[d]++] = (u16)(i % OSK_ROOF_N | (i / OSK_ROOF_N) << 8);
        }
        for (n = 0; !pass && n < 2u * 32u * 32u + 1u; n++) at_d2[n + 1u] = (u16)(at_d2[n + 1u] + at_d2[n]);
    }
    m->made = 1;
}

/* Looks at up to `rays` more squares within `reach` of the camera, the nearest unknown ones first; when all are known, at one
 * a call again (a cell came in, a gate opened). Returns how many rays that took. */
static inline u32 osk_roof_update(OskRoofMap *m, const f32 cam[3], f32 reach, u32 rays, OskRoofRayFn ray, void *user) {
    const s32 hx = osk_roof_square(cam[0]), hy = osk_roof_square(cam[1]);
    if (!m->made) osk_roof_reset(m);
    if (hx != m->here[0] || hy != m->here[1]) m->here[0] = hx, m->here[1] = hy, m->next = 0;
    const f32 r = reach / OSK_ROOF_CELL + 1.f, r2 = r * r;
    u32 did = 0, seen = 0;
    while (did < rays && seen++ < 512u) {
        if (m->next >= OSK_ROOF_N * OSK_ROOF_N) { m->next = 0; break; }
        const u16 o = m->near_first[m->next];
        const s32 dx = (s32)(o & 255u) - 32, dy = (s32)(o >> 8) - 32, x = hx + dx, y = hy + dy;
        if ((f32)(dx * dx + dy * dy) > r2) { m->next = 0; break; }
        const u32 k = osk_roof_slot(x, y);
        const int has = m->known[k] && m->at[k][0] == (s16)x && m->at[k][1] == (s16)y;
        m->next++;
        if (has && --m->known[k]) continue; /* looked at again after 250 rounds */
        const f32 from[3] = {((f32)x + 0.5f) * OSK_ROOF_CELL, ((f32)y + 0.5f) * OSK_ROOF_CELL, cam[2] + OSK_ROOF_UP};
        f32 z = 0.f;
        const int hit = ray(user, from, OSK_ROOF_UP + OSK_ROOF_DOWN, &z);
        m->top[k] = hit ? z : OSK_ROOF_OPEN;
        m->at[k][0] = (s16)x, m->at[k][1] = (s16)y, m->known[k] = 250;
        m->roofs += hit != 0;
        did++;
    }
    return did;
}
/* The height under which nothing falls at that spot; OSK_ROOF_OPEN where nothing is known. */
static inline f32 osk_roof_top(const OskRoofMap *m, s32 x, s32 y) {
    const u32 k = osk_roof_slot(x, y);
    return m->known[k] && m->at[k][0] == (s16)x && m->at[k][1] == (s16)y ? m->top[k] : OSK_ROOF_OPEN;
}

#endif
