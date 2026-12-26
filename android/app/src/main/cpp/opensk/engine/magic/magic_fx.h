/* engine/magic visuals (Agent M1): hand glows, flame streams, beams, projectiles, shout waves, Candlelight orb and
 * impact bursts for the OskMagic state, drawn as camera-facing glow discs.
 *
 * Fallback art: the converted paks hold no magic meshes (meshes/magic NIFs are NiParticleSystems, never converted,
 * and not in meshes_needed), so magic_fx builds its own tiny OSKM meshes at init through OskGpuApi: one 9-vertex /
 * 8-triangle disc per (family, intensity), vertex colour core -> transparent rim, EFFECT material, additive
 * (NiAlpha src SRC_ALPHA / dst ONE -> effect_v + effect_add_f, the E3 effect path; no texture, no new shader).
 *
 * Fill budget (HARDWARE_CONSTRAINTS.md: blending ~15x opaque fill cost on the SGX): every sprite's projected radius is
 * capped (max_sprite_px) and the sum of projected disc areas per frame is capped (px_budget); sprites past the budget
 * are dropped, important ones first (hands, projectiles, waves, then streams and bursts). Draw cap max_sprites.
 * Each sprite = 1 draw + 8 triangles in OSK_PASS_TRANSLUCENT. */
#ifndef OSK_MAGIC_FX_H
#define OSK_MAGIC_FX_H

#include "common/draw.h"
#include "magic/magic.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct OskMagicFxConfig {
    f32 px_budget;       /* sum of projected sprite areas per frame, pixels^2 (default 30000 = 5.7% of 960x544) */
    f32 max_sprite_px;   /* projected radius cap (default 36 px) */
    u32 max_sprites;     /* draws per frame (default 40) */
    f32 viewport_h;      /* 544 */
} OskMagicFxConfig;

typedef struct OskMagicFxStats {
    u32 meshes;          /* glow meshes created (14 expected) */
    u32 sprites, draws, tris;
    u32 dropped_budget;  /* sprites skipped by the fill / draw budget this frame */
    u32 shrunk;          /* sprites whose radius hit the px cap */
    f32 est_px;          /* estimated blended pixels (sum of disc areas) this frame */
    u32 particles;       /* live pooled particles (streams, bursts) */
    u32 build_us;
} OskMagicFxStats;

void osk_magic_fx_default_config(OskMagicFxConfig *c);
/* Creates the glow meshes (main thread, needs the renderer). gpu NULL: state only, no draws (tests). */
OskResult osk_magic_fx_init(const OskGpuApi *gpu, const OskMagicFxConfig *cfg);
void osk_magic_fx_shutdown(void);
/* Advances pooled particles and emits new ones from the magic state. */
void osk_magic_fx_update(const OskMagic *m, f32 dt);
/* Emits a billowing cone of dragon fire breath (hot yellow-orange flame core + dark smoke + embers) from `origin` along `dir`. */
void osk_magic_fx_dragon_breath(const f32 origin[3], const f32 dir[3], f32 intensity);
/* Appends this frame's sprites (camera-facing, budgeted). Returns draws added. */
u32 osk_magic_fx_build_draws(const OskFrameView *v, OskDrawList *out);
const OskMagicFxStats *osk_magic_fx_stats(void);

#ifdef __cplusplus
}
#endif

#endif
