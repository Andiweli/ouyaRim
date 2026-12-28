/* Host test: T-CHARS actor shading (engine/gfx/gfx_actorshade.h): material blocks of the HAIR / FACEGEN classes, the
 * per-draw uTint from OskDrawItem.actor_tint, pre-v1.6 compatibility, and the CPU references of the fragment maths
 * checked against values measured on the real data (NPC_ 00035533: FemaleHead.dds mean 0.294, facetint mean 0.87,
 * BlankDetailmap mean 0.243 / 0.251, QNAM 0.867). */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "common/draw.h"
#include "gfx/gfx_actorshade.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
#define NEAR(a, b, e) (fabsf((a) - (b)) < (e))

int main(void) {
    f32 x[4] = {9, 9, 9, 9};
    /* HAIR: NIF tint bytes (c * 128) -> EXTRA0 rgb */
    OskMaterial h;
    memset(&h, 0, sizeof h);
    h.shader_class = OSK_SHADER_HAIR;
    h.effect_lighting = 70; h.sky_object = 75; h.sky_layer = 85;  /* HairFemaleElder02: 0.549 0.588 0.667 */
    CHECK(osk_actorshade_block(x, &h) == 1);
    CHECK(NEAR(x[0], 0.547f, 1e-3f) && NEAR(x[1], 0.586f, 1e-3f) && NEAR(x[2], 0.664f, 1e-3f) && x[3] == 0.0f);
    CHECK(osk_actorshade_hair_tinted(&h));
    /* pre-v1.6 HAIR: no bytes -> white, not "tinted" (keeps lit_skin_v + vertex colours) */
    h.effect_lighting = h.sky_object = h.sky_layer = 0;
    CHECK(osk_actorshade_block(x, &h) == 1 && x[0] == 1.0f && x[2] == 1.0f);
    CHECK(!osk_actorshade_hair_tinted(&h));
    /* issue 4: alpha-tested normal-mapped SKIN / FACEGEN (the Khajiit heads, chargen.osk: 0x04818139, alpha ref 73) take the
     * _at twins of the actor programs; hair, effects and materials without a normal map keep their programs */
    {
        OskMaterial k;
        memset(&k, 0, sizeof k);
        k.flags = 0x04818139u;
        k.alpha_ref = 73;
        k.shader_class = OSK_SHADER_SKIN;
        CHECK(osk_actorshade_alpha_twin(&k));
        k.shader_class = OSK_SHADER_FACEGEN;
        CHECK(osk_actorshade_alpha_twin(&k));
        k.shader_class = OSK_SHADER_HAIR;
        CHECK(!osk_actorshade_alpha_twin(&k));
        k.shader_class = OSK_SHADER_SKIN;
        k.flags &= ~(u32)OSK_MAT_ALPHA_TEST; /* the other races' heads (0x04818128): the plain programs */
        CHECK(!osk_actorshade_alpha_twin(&k));
        k.flags = OSK_MAT_ALPHA_TEST;
        CHECK(!osk_actorshade_alpha_twin(&k));
        k.flags = OSK_MAT_ALPHA_TEST | OSK_MAT_NORMAL_MAP | OSK_MAT_EFFECT;
        CHECK(!osk_actorshade_alpha_twin(&k));
    }
    /* EFFECT materials reuse the same bytes for effect lighting / sky fields: never touched */
    OskMaterial e;
    memset(&e, 0, sizeof e);
    e.shader_class = OSK_SHADER_EFFECT; e.flags = OSK_MAT_EFFECT; e.effect_lighting = 200;
    x[0] = 5.0f;
    CHECK(osk_actorshade_block(x, &e) == 0 && x[0] == 5.0f);
    f32 rgb[3];
    osk_material_tint(&e, rgb);
    CHECK(rgb[0] == 1.0f);
    /* FACEGEN: detail flag */
    OskMaterial f;
    memset(&f, 0, sizeof f);
    f.shader_class = OSK_SHADER_FACEGEN;
    f.env_key = 0x1234;
    CHECK(osk_actorshade_block(x, &f) == 1 && x[0] == 1.0f && x[1] == 0.0f);
    f.env_key = 0;
    CHECK(osk_actorshade_block(x, &f) == 1 && x[0] == 0.0f);
    /* per-draw uTint: skin scale 1 (QNAM 0.867 -> 221), hair scale 2 (HCLF 46 4b 55 -> the NIF tint), none */
    OskDrawItem it;
    memset(&it, 0, sizeof it);
    f32 u[4];
    osk_actorshade_tint_uniform(u, it.actor_tint);
    CHECK(u[0] == 0.0f && u[3] == 0.0f);
    it.actor_tint[0] = it.actor_tint[1] = it.actor_tint[2] = 221; it.actor_tint[3] = 1;
    osk_actorshade_tint_uniform(u, it.actor_tint);
    CHECK(NEAR(u[0], 0.867f, 1e-3f) && u[3] == 1.0f);
    it.actor_tint[0] = 0x46; it.actor_tint[1] = 0x4b; it.actor_tint[2] = 0x55; it.actor_tint[3] = 2;
    osk_actorshade_tint_uniform(u, it.actor_tint);
    CHECK(NEAR(u[0], 0.549f, 1e-3f) && NEAR(u[1], 0.588f, 1e-3f) && NEAR(u[2], 0.667f, 1e-3f));
    /* what mirrors fades by how much of it is there and is never brighter than itself (Half Moon Mill's white wheel) */
    for (u32 full = 0; full <= 255u; full += 51u) {
        osk_actorshade_fade(it.actor_tint, full);
        osk_actorshade_tint_uniform(u, it.actor_tint);
        for (int k = 0; k < 3; k++) CHECK(full == 255u ? it.actor_tint[3] == 0 : NEAR(u[k], (f32)full / 255.f, 1e-4f));
    }
    /* fragment maths: neutral tint 0.5 leaves the colour unchanged; tint 1 -> 2c - c^2; 0 -> c^2 */
    for (f32 c = 0.0f; c <= 1.0f; c += 0.125f) {
        CHECK(NEAR(osk_actorshade_ref_rgb_tint(c, 0.5f), c, 1e-6f));
        CHECK(NEAR(osk_actorshade_ref_rgb_tint(c, 1.0f), 2.0f * c - c * c, 1e-6f));
        CHECK(NEAR(osk_actorshade_ref_rgb_tint(c, 0.0f), c * c, 1e-6f));
    }
    /* real data: BlankDetailmap ~neutral, head and body with the same tint come out equal (no neck seam) */
    CHECK(NEAR(osk_actorshade_ref_detail(64.0f / 255.0f, 1, 1), 1.0f, 0.01f));
    CHECK(NEAR(osk_actorshade_ref_detail(62.0f / 255.0f, 1, 0), 0.984f, 0.01f));
    CHECK(osk_actorshade_ref_detail(0.9f, 0, 0) == 1.0f);
    f32 head = osk_actorshade_ref_facegen(0.294f, 0.87f, 64.0f / 255.0f, 1, 1);
    f32 body = osk_actorshade_ref_rgb_tint(0.286f, 0.867f);
    CHECK(NEAR(head, 0.447f, 0.01f) && NEAR(body, 0.436f, 0.01f) && fabsf(head - body) < 0.02f);
    /* hair: green mask 0 -> untinted, 1 -> full tint */
    CHECK(osk_actorshade_ref_hair(0.55f, 0.0f) == 1.0f && NEAR(osk_actorshade_ref_hair(0.55f, 1.0f), 0.55f, 1e-6f));
    /* T-CHARS2 [v1.8]: subsurface gating (flag + key + class), EYE block, soft-light reference */
    OskMaterial k;
    memset(&k, 0, sizeof k);
    k.shader_class = OSK_SHADER_SKIN;
    k.flags = OSK_MAT_SUBSURFACE;
    CHECK(!osk_actorshade_subsurface(&k)); /* flag without a key */
    k.env_mask_key = 0x55;
    CHECK(osk_actorshade_subsurface(&k));
    k.shader_class = OSK_SHADER_FACEGEN;
    CHECK(osk_actorshade_subsurface(&k));
    k.shader_class = OSK_SHADER_LIT_NM;
    CHECK(!osk_actorshade_subsurface(&k));
    k.shader_class = OSK_SHADER_SKIN;
    k.flags = 0; /* pre-v1.8 paks: env_mask_key alone does not select the subsurface programs */
    CHECK(!osk_actorshade_subsurface(&k));
    OskMaterial y;
    memset(&y, 0, sizeof y);
    y.shader_class = OSK_SHADER_EYE;
    y.env_scale = 1.3f;
    y.env_mask_key = 0x77;
    CHECK(osk_actorshade_block(x, &y) == 1 && NEAR(x[0], 1.3f, 1e-6f) && x[1] == 1.0f);
    y.env_mask_key = 0;
    CHECK(osk_actorshade_block(x, &y) == 1 && x[1] == 0.0f);
    /* soft light (Skyrim p800c07): w = 0 -> nothing; FemaleHead LightingEffect1 0.4: 0.198 at the terminator, 0 at
     * N.L <= -w, peaking on the lit side (0.290 at N.L 0.2) and gone at N.L = 1 */
    for (f32 n = -1.0f; n <= 1.0f; n += 0.25f) CHECK(osk_actorshade_ref_soft(n, 0.0f) == 0.0f);
    CHECK(NEAR(osk_actorshade_ref_soft(0.0f, 0.4f), 0.1983f, 1e-3f));
    CHECK(osk_actorshade_ref_soft(-0.4f, 0.4f) == 0.0f && osk_actorshade_ref_soft(-0.8f, 0.4f) == 0.0f);
    CHECK(NEAR(osk_actorshade_ref_soft(-0.2f, 0.4f), 0.0554f, 1e-3f));
    CHECK(NEAR(osk_actorshade_ref_soft(0.2f, 0.4f), 0.2896f, 1e-3f));
    CHECK(NEAR(osk_actorshade_ref_soft(1.0f, 0.4f), 0.0f, 1e-6f));
    if (fails) { printf("gfx_actorshade: %d failure(s)\n", fails); return 1; }
    printf("gfx_actorshade: all checks passed\n");
    return 0;
}
