/* What this renderer leaves out: shadows, the local map picture, frame sequences. */
#include "gles.h"
#include "gfx/gfx_bench.h"

f32 osk_gfx_scene_luma(f32 *s) { if (s) *s = -1.f; return -1.f; }
void osk_gfx_set_sunmap(const u8 *p, u32 w, u32 h, f32 x, f32 y, f32 s, f32 k, u32 g) { (void)p; (void)w; (void)h; (void)x; (void)y; (void)s; (void)k; (void)g; }
void osk_gfx_shadow_prepare(const OskFrameView *v, const OskDrawList *l) { (void)v; (void)l; }
int osk_gfx_shadow_wants_casters(void) { return 0; }
int osk_gfx_local_map(const OskFrameView *v, OskDrawList *l, const u8 *f) { (void)v; (void)l; (void)f; return 0; }
int osk_gfx_local_map_under(const OskFrameView *v, OskDrawList *l) { (void)v; (void)l; return 0; }
void osk_gfx_local_map_close(void) {}
u32 osk_gfx_sunverts_alloc(u32 b) { (void)b; return 0; }
void osk_gfx_sunverts_write(u32 b, u32 a, const void *d, u32 n) { (void)b; (void)a; (void)d; (void)n; }
void osk_gfx_sunverts_free(u32 b) { (void)b; }
void osk_gfx_sunverts_prewarm(void) {}
int gfx_seq_init(u32 n, u32 d) { (void)n; (void)d; return -1; }
void gfx_seq_record(int on) { (void)on; }
u32 gfx_seq_count(void) { return 0; }
int gfx_seq_write(const char *p) { (void)p; return -1; }
