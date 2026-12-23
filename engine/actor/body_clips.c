#include "actor/body_clips.h"

#include <stdlib.h>
#include <string.h>

#include "asset/pak.h"
#include "core/log.h"
#include <osk/hash.h>

static struct { void *mem; OskBodyFxTable t; } S;

const char *osk_body_clips_use(const void *table, u32 size) {
    const char *bad = osk_bodyfx_open(&S.t, table, size);
    if (bad) memset(&S.t, 0, sizeof S.t);
    return bad;
}
void osk_body_clips_init(void) {
    OskPak *pak = NULL;
    const OskPakEntry *e = osk_assets_find(osk_path_key(OSK_BODYFX_KEY_PATH), &pak);
    if (S.mem || !e || !(S.mem = malloc(e->size))) return;
    const char *bad = osk_pak_read_sync(pak, e, 0, S.mem, e->size) == (s64)e->size ? osk_body_clips_use(S.mem, (u32)e->size) : "cannot be read";
    if (!bad) { OSK_LOGI("actor: %u models with sequences of their own", (unsigned)S.t.models); return; }
    OSK_LOGW("actor: the bodies' sequences: %s", bad);
    free(S.mem), S.mem = NULL;
}
void osk_body_clips_shutdown(void) {
    free(S.mem);
    memset(&S, 0, sizeof S);
}
int osk_body_clips_known(u32 name) {
    for (u32 i = 0; i < S.t.models; i++)
        for (u32 k = 0; k < S.t.model[i].clip_count; k++) if (S.t.clip[S.t.model[i].clip_first + k].name == name) return 1;
    return 0;
}
u32 osk_body_clips_node(u64 model) {
    const OskBodyFxModel *m = osk_bodyfx_model(&S.t, model);
    return m ? m->node : 0;
}

void osk_body_clip_begin(OskBodyClip *c, u64 mesh_key) {
    memset(c, 0, sizeof *c);
    const OskBodyFxModel *m = osk_bodyfx_model(&S.t, mesh_key);
    if (!m || !m->clip_count) return;
    c->model = m;
    osk_body_clip_reset(c);
}
void osk_body_clip_reset(OskBodyClip *c) {
    c->age = 0.f;
    if (c->model) c->clip = osk_bodyfx_clip(&S.t, c->model, osk_bodyfx_name("BloodReset"), NULL); /* (a graph that starts there) */
}
void osk_body_clip_event(OskBodyClip *c, u32 name, f32 age) {
    const OskBodyFxClip *n = c->model ? osk_bodyfx_clip(&S.t, c->model, name, c->clip) : NULL;
    if (n) c->clip = n, c->age = age > 0.f ? age : 0.f;
}
int osk_body_clip_began(const OskBodyClip *c, u32 part) {
    OskBodyClip was = *c;
    OskBodyLook k;
    was.age = 0.f;
    return osk_body_clip_look(&was, part, &k) >= 0;
}
int osk_body_clip_look(const OskBodyClip *c, u32 part, OskBodyLook *out) {
    osk_look_none(out);
    if (!c->clip) return 0;
    const f32 at = c->age < c->clip->stop ? c->age : c->clip->stop;
    f32 v[3], mult = 1.f, rgb[3];
    int any = 0, glows = 0;
    for (u32 i = 0; i < c->clip->track_count; i++) {
        const OskBodyFxTrack *r = &S.t.track[c->clip->track_first + i];
        if (r->part != part) continue;
        osk_bodyfx_value(&S.t, r, at, v);
        any = 1;
        if (r->target == OSK_BODYFX_CUT) out->cut = v[0] < 0.f ? 0.f : v[0];
        else if (r->target == OSK_BODYFX_ALPHA) out->alpha = v[0] < 0.f ? 0.f : v[0];
        else if (r->target == OSK_BODYFX_GLOW) mult = v[0], glows |= 1;
        else if (r->target == OSK_BODYFX_GLOW_COLOR) memcpy(rgb, v, sizeof rgb), glows |= 2;
    }
    if (glows == 3) for (int k = 0; k < 3; k++) out->glow[k] = rgb[k] * mult > 0.f ? rgb[k] * mult : 0.f;
    return out->cut >= 255.f || (out->alpha >= 0.f && out->alpha <= 0.004f) ? -1 : any;
}
