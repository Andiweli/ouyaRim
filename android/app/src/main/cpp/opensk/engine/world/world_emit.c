/* External emittance (osk/emittance.h): ref form id -> time-of-day colour that tints the ref's emissive / effect
 * colour (OskDrawItem.tint). The table is optional (emittance.osk); without it no draw is tinted. Main thread. */
#include "world/world.h"

#include <osk/emittance.h>

#include <string.h>

#define EMIT_MAX_CURVES 1024u

static struct {
    const OskEmitCurve *curves;
    const OskEmitRef *refs, *lights;
    u32 curve_count, ref_count, light_count;
    u8 cur[EMIT_MAX_CURVES][4]; /* rgb, [3] = 255 (active) */
} E;

int osk_world_emit_set(const void *payload, u32 size) {
    memset(&E, 0, sizeof E);
    if (!payload) return 0;
    const OskEmitHeader *h = (const OskEmitHeader *)payload;
    if (size < sizeof *h || h->magic != OSK_EMIT_MAGIC || h->version != OSK_EMIT_VERSION ||
        h->curve_count > EMIT_MAX_CURVES || (h->curve_offset & 3u) || (h->ref_offset & 3u) ||
        (u64)h->curve_offset + (u64)h->curve_count * sizeof(OskEmitCurve) > size ||
        (u64)h->ref_offset + (u64)h->ref_count * sizeof(OskEmitRef) > size)
        return -1;
    const OskEmitRef *refs = (const OskEmitRef *)((const u8 *)payload + h->ref_offset);
    for (u32 i = 0; i < h->ref_count; i++)
        if (refs[i].curve >= h->curve_count || (i && refs[i].ref_form_id <= refs[i - 1].ref_form_id)) return -1;
    const OskEmitRef *li = (const OskEmitRef *)((const u8 *)payload + h->light_offset);
    if (h->light_count) {
        if ((h->light_offset & 3u) || (u64)h->light_offset + (u64)h->light_count * sizeof(OskEmitRef) > size) return -1;
        for (u32 i = 0; i < h->light_count; i++)
            if (li[i].curve >= h->curve_count || (i && li[i].ref_form_id <= li[i - 1].ref_form_id)) return -1;
    }
    E.curves = (const OskEmitCurve *)((const u8 *)payload + h->curve_offset);
    E.refs = refs;
    E.curve_count = h->curve_count;
    E.ref_count = h->ref_count;
    E.lights = li;
    E.light_count = h->light_count;
    static const f32 day[4] = {0, 1, 0, 0};
    osk_world_emit_update(day);
    return (int)E.ref_count;
}

u32 osk_world_emit_count(void) { return E.ref_count; }

void osk_world_emit_update(const f32 tod_weight[4]) {
    for (u32 c = 0; c < E.curve_count; c++) {
        for (int k = 0; k < 3; k++) {
            f32 v = 0;
            for (int t = 0; t < 4; t++) v += tod_weight[t] * (f32)E.curves[c].color[t][k];
            E.cur[c][k] = (u8)(v < 0 ? 0 : v > 255.f ? 255 : (int)(v + 0.5f));
        }
        E.cur[c][3] = 255;
    }
}

static const u8 *lookup(const OskEmitRef *r, u32 n, u32 form) {
    u32 lo = 0, hi = n;
    while (lo < hi) {
        u32 mid = (lo + hi) >> 1;
        if (r[mid].ref_form_id < form) lo = mid + 1;
        else hi = mid;
    }
    return lo < n && r[lo].ref_form_id == form ? E.cur[r[lo].curve] : NULL;
}

const u8 *osk_world_emit_lookup(u32 ref_form_id) { return lookup(E.refs, E.ref_count, ref_form_id); }

s32 osk_world_emit_curve_index(u32 ref_form_id) {
    u32 lo = 0, hi = E.ref_count;
    while (lo < hi) {
        u32 mid = (lo + hi) >> 1;
        if (E.refs[mid].ref_form_id < ref_form_id) lo = mid + 1;
        else hi = mid;
    }
    return lo < E.ref_count && E.refs[lo].ref_form_id == ref_form_id ? (s32)E.refs[lo].curve : -1;
}

const u8 *osk_world_emit_curve_color(u32 curve) {
    if (curve >= OSK_WORLD_CLOUD_CURVES) return osk_world_cloud_color(curve - OSK_WORLD_CLOUD_CURVES);
    return curve < E.curve_count ? E.cur[curve] : NULL;
}

s32 osk_world_emit_ref_curve(u32 ref_form_id, u32 base_form_id, u16 ref_flags) {
    const s32 c = osk_world_cloud_kind(base_form_id, ref_flags);
    return c >= 0 ? (s32)(OSK_WORLD_CLOUD_CURVES + (u32)c) : E.ref_count ? osk_world_emit_curve_index(ref_form_id) : -1;
}

const u8 *osk_world_emit_light(u32 ref_form_id) { return lookup(E.lights, E.light_count, ref_form_id); }
