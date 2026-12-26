/* Effect shaders (EFSH) on bodies over time: what the layer drawn over a body (OskMembrane, common/draw.h) looks like at any
 * moment, as Skyrim's own update does it (TESV.exe 0x499220 with 0x497a70 the alpha, 0x497c70 the colours). No resources and no
 * bodies in here: who wears which is the app's (engine/app/body_looks.h). */
#ifndef OSK_FX_BODY_FX_H
#define OSK_FX_BODY_FX_H

#include <osk/records_parity.h>

#include "common/draw.h"

/* fEffectShaderFillEdgeMinFadeRate: what an ending layer loses a second at least */
#define OSK_BODY_FX_MIN_FADE 0.05f

typedef struct OskBodyFx {
    const OskRecEfshData *d;
    f32 t;              /* seconds since it began */
    f32 fill_a, edge_a; /* before they pulse */
    f32 uv[2];
    u8 ending;          /* set it: the layer goes, by the shader's own fade */
} OskBodyFx;

/* An alpha's next value: up to `full` in `in` seconds, there for `hold`, down to `rest` in `out`, and stays; once `ending` (and past
 * the first two) down to nothing. */
f32 osk_body_fx_alpha(f32 prev, f32 dt, f32 t, int ending, f32 in, f32 hold, f32 out, f32 full, f32 rest);

void osk_body_fx_start(OskBodyFx *x, const OskRecEfsh *e);
/* One frame on. 0 = it has ended. */
int osk_body_fx_step(OskBodyFx *x, f32 dt);
/* Its holes now: 0..255, what the holes texture's alpha has over that is gone (TESV.exe 0x499220). */
f32 osk_body_fx_holes(const OskRecEfshData *d, f32 t);
/* What it looks like now (textures and up are the caller's). 0 = nothing to be seen. */
int osk_body_fx_look(const OskBodyFx *x, const OskRecEfsh *e, OskMembrane *out);

#endif
