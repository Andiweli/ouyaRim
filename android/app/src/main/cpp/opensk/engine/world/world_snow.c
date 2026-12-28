/* T-SNOW projected snow (osk/snow.h): STAT form id -> ramp index of the refs that carry it (OskDrawItem.snow). The table is
 * optional (snow.osk); without it no draw is changed. Main thread. */
#include "world/world.h"

#include <osk/snow.h>
#include <osk/sunshade.h>

#include <string.h>

static struct {
    const OskSnowStat *stats;
    u32 stat_count, param_count;
    f32 ramp[OSK_SNOW_MAX_PARAMS][4]; /* ramp_scale, ramp_bias, its colour to that of snow (shader_abi.h OSK_D_SNOW_TINT), 1 = it glows */
} N;

int osk_world_snow_set(const void *payload, u32 size) {
    N.stat_count = N.param_count = 0;
    if (!payload) return 0;
    const OskSnowHeader *h = (const OskSnowHeader *)payload;
    if (size < sizeof *h || h->magic != OSK_SNOW_MAGIC || h->version != OSK_SNOW_VERSION ||
        h->param_count > OSK_SNOW_MAX_PARAMS || (h->param_offset & 3u) || (h->stat_offset & 3u) ||
        (u64)h->param_offset + (u64)h->param_count * sizeof(OskSnowParam) > size ||
        (u64)h->stat_offset + (u64)h->stat_count * sizeof(OskSnowStat) > size)
        return -1;
    const OskSnowStat *st = (const OskSnowStat *)((const u8 *)payload + h->stat_offset);
    for (u32 i = 0; i < h->stat_count; i++)
        if (st[i].param >= h->param_count || (i && st[i].base_form_id <= st[i - 1].base_form_id)) return -1;
    const OskSnowParam *p = (const OskSnowParam *)((const u8 *)payload + h->param_offset);
    for (u32 i = 0; i < h->param_count; i++) {
        N.ramp[i][0] = p[i].ramp_scale;
        N.ramp[i][1] = p[i].ramp_bias;
        static const f32 k_snow[3] = {0.445f, 0.483f, 0.525f}; /* shader_abi.h OSK_SNOW_RGB */
        u32 c = 0;
        for (u32 k = 0; k < 3; k++) {
            const f32 v = p[i].color[k] / k_snow[k] * 0.5f + 0.5f; /* half of the ratio, 0..255 */
            c = c << 8 | (u32)(v > 255.0f ? 255.0f : v);
        }
        N.ramp[i][2] = (f32)c;
        N.ramp[i][3] = p[i].flags & OSK_SNOWF_GLOW ? 1.0f : 0.0f;
    }
    N.stats = st;
    N.stat_count = h->stat_count;
    N.param_count = h->param_count;
    return (int)N.stat_count;
}

u32 osk_world_snow_count(void) { return N.stat_count; }

const f32 (*osk_world_snow_ramps(u32 *count))[4] {
    *count = N.param_count;
    return (const f32 (*)[4])N.ramp;
}

u8 osk_world_snow_lookup(u32 base_form_id) {
    u32 lo = 0, hi = N.stat_count;
    while (lo < hi) {
        u32 mid = (lo + hi) >> 1;
        if (N.stats[mid].base_form_id < base_form_id) lo = mid + 1;
        else hi = mid;
    }
    return lo < N.stat_count && N.stats[lo].base_form_id == base_form_id ? (u8)(N.stats[lo].param + 1u) : 0;
}

/* ---- what the sun does not reach (osk/sunshade.h) ---- */
static struct {
    const u32 *ref;
    const u32 *shade;
    u32 count;
} U;

int osk_world_shade_set(const void *payload, u32 size) {
    U.count = 0;
    if (!payload) return 0;
    const OskSunShadeHeader *h = (const OskSunShadeHeader *)payload;
    if (size < sizeof *h || h->magic != OSK_SUNSHADE_MAGIC || h->version != OSK_SUNSHADE_VERSION || (u64)sizeof *h + (u64)h->count * 8u > size) return -1;
    U.ref = (const u32 *)(h + 1);
    U.shade = U.ref + h->count;
    U.count = h->count;
    return (int)U.count;
}

u32 osk_world_shade_lookup(u32 form_id) {
    u32 lo = 0, hi = U.count;
    while (lo < hi) {
        const u32 mid = (lo + hi) >> 1;
        if (U.ref[mid] < form_id) lo = mid + 1;
        else hi = mid;
    }
    return lo < U.count && U.ref[lo] == form_id ? U.shade[lo] : 0;
}
