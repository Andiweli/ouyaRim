#include "anim_props.h"

u32 osk_anim_props_of(const void *aobj, u64 clip, OskClipProp out[OSK_ANIM_PROPS_MAX]) {
    const OskRecList *l = aobj && clip ? (const OskRecList *)osk_rec_find(aobj, (u32)clip) : NULL;
    if (!l) return 0;
    const OskClipProp *p = (const OskClipProp *)osk_rec_list(aobj, *l, sizeof(OskClipProp) / 4);
    u32 n = 0;
    for (u32 i = 0; i < l->count && n < OSK_ANIM_PROPS_MAX; i++)
        if (p[i].clip_hi == (u32)(clip >> 32)) out[n++] = p[i];
    return n;
}

int osk_anim_prop_shown(const OskClipProp *p, f32 t, f32 duration) {
    const f32 from = p->from < 0.f ? duration + p->from : p->from;
    const f32 until = p->until > 0.f ? p->until : duration + p->until;
    return t >= from && (t < until || p->until == 0.f);
}
