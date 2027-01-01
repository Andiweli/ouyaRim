/* What this renderer leaves out: shadows, the local map picture, frame sequences. */
#include "gles.h"
#include "gfx/gfx_bench.h"

f32 osk_gfx_scene_luma(f32 *s) { if (s) *s = -1.f; return -1.f; }
u32 osk_gfx_luma_points(u8 l[32 * 18]) { (void)l; return 0; }
int osk_gfx_mesh_check(OskGpuMesh m, char *b, u32 n) { (void)m; if (n) b[0] = 0; return 0; }
void osk_gfx_program_check(void) {}
void osk_gfx_set_sunmap(const u8 *p, u32 w, u32 h, f32 x, f32 y, f32 s, f32 k, u32 g) { (void)p; (void)w; (void)h; (void)x; (void)y; (void)s; (void)k; (void)g; }
void osk_gfx_shadow_prepare(const OskFrameView *v, const OskDrawList *l) { (void)v; (void)l; }
int osk_gfx_local_map(const OskFrameView *v, OskDrawList *l, const u8 *f) { (void)v; (void)l; (void)f; return 0; }
int osk_gfx_local_map_under(const OskFrameView *v, OskDrawList *l) { (void)v; (void)l; return 0; }
void osk_gfx_local_map_close(void) {}
u32 osk_gfx_sunverts_alloc(u32 b) { (void)b; return 0; }
void osk_gfx_sunverts_write(u32 b, u32 a, const void *d, u32 n) { (void)b; (void)a; (void)d; (void)n; }
void osk_gfx_sunverts_free(u32 b) { (void)b; }
int gfx_seq_init(u32 n, u32 d) { (void)n; (void)d; return -1; }
void gfx_seq_record(int on) { (void)on; }
u32 gfx_seq_count(void) { return 0; }
int gfx_seq_write(const char *p) { (void)p; return -1; }
/* no shadow map, no cube maps, no full-screen passes (Tegra 3) */
void osk_gfx_set_shadows(int on, int live) { (void)on; (void)live; }
void osk_gfx_set_shine(int on) { (void)on; }
void osk_gfx_post(const OskPostFx *fx) { (void)fx; }
void osk_gfx_set_gpu_timing(u32 period) { (void)period; }
void osk_gfx_set_gpu_timing_ex(u32 period, int split) { (void)period; (void)split; }
void osk_gfx_audit(OskGfxAudit *out, int log_details) { (void)log_details; if (out) memset(out, 0, sizeof *out); }
void osk_gfx_boot_over(void (*give_back)(void)) { if (give_back) give_back(); }
