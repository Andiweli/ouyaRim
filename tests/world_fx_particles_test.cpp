// Particle runtime fixes reached from the world (engine/fx/particles.c):
//  - a strip emitter with more ribbons than their memory holds must not write past its end;
//  - the menu's model takes its fade alpha every frame, not only when the model changes;
// The frame allocator is replaced here (core/frame.c is then not linked from the archive): every frame allocation gets a
// guard band, checked after each frame. (The menu init's world-cell replay is covered in world_stream_test.cpp.)
#include "asset_mock_gpu.h"

#include <cstdio>
#include <cstring>
#include <vector>

extern "C" {
#include <osk/particles.h>
#include <osk/mesh.h>
#include "core/frame.h"
#include "fx/particles.h"
#include "world/world.h"
#include "world/synth_mesh.h"
}
#include "world_view_util.h"

static int g_fail = 0;
#define TCHECK(c)                                                                                        \
    do {                                                                                                \
        if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); g_fail = 1; }               \
    } while (0)

// ---------------------------------------------------------------- guarded frame allocator
enum { GUARD = 256, ARENA = 8 << 20 };
static u8 *g_arena[2];
static size_t g_used[2];
static u32 g_cur, g_frame_failures;
struct Guard { u8 *at; };
static std::vector<Guard> g_guards;
static int g_guard_hit;

extern "C" {
void (*g_osk_render_sync)(void);
int (*g_osk_render_busy)(void);
void osk_frame_init(void *, size_t) {
    g_arena[0] = new u8[ARENA];
    g_arena[1] = new u8[ARENA];
    g_used[0] = g_used[1] = 0;
}
void osk_frame_shutdown(void) {
    delete[] g_arena[0];
    delete[] g_arena[1];
    g_arena[0] = g_arena[1] = nullptr;
}
void *osk_frame_alloc(size_t size, size_t align) {
    if (!align) align = 16;
    size_t start = (g_used[g_cur] + align - 1) & ~(align - 1);
    if (start + size + GUARD > ARENA) { g_frame_failures++; return nullptr; }
    u8 *p = g_arena[g_cur] + start;
    std::memset(p + size, 0xA5, GUARD);
    g_guards.push_back({p + size});
    g_used[g_cur] = start + size + GUARD;
    return p;
}
static void check_guards() {
    for (const Guard &g : g_guards)
        for (int i = 0; i < GUARD; i++)
            if (g.at[i] != 0xA5) { g_guard_hit = 1; break; }
}
void osk_frame_next(void) {
    check_guards();
    g_guards.clear();
    g_cur ^= 1u;
    g_used[g_cur] = 0;
}
size_t osk_frame_capacity(void) { return ARENA; }
size_t osk_frame_used(void) { return g_used[g_cur]; }
size_t osk_frame_peak(void) { return ARENA; }
u32 osk_frame_failures(void) { return g_frame_failures; }

}

static const u32 kBase = 0x00012345u;
static const u64 kKey = 0x1234;

// header 64 | set 32 @64 | base 8 @96 (pad to 112) | emitter 464 @112 | material 112 @576 | end 688
static std::vector<u8> make_payload(u16 flags, f32 speed, f32 radius, f32 birth) {
    std::vector<u8> b(688, 0);
    OskPsysHeader *h = (OskPsysHeader *)b.data();
    h->magic = OSK_PSYS_MAGIC;
    h->version = OSK_PSYS_VERSION;
    h->set_count = 1, h->set_offset = 64;
    h->base_count = 1, h->base_offset = 96;
    h->emitter_count = 1, h->emitter_offset = 112;
    h->material_count = 1, h->material_offset = 576;
    h->point_offset = h->uv_offset = 688;
    OskPsysSet *s = (OskPsysSet *)(b.data() + 64);
    s->mesh_key = kKey;
    s->emitter_count = 1;
    s->sphere[2] = 100.f, s->sphere[3] = 200.f;
    OskPsysBase *bs = (OskPsysBase *)(b.data() + 96);
    bs->form_id = kBase;
    OskPsysEmitter *e = (OskPsysEmitter *)(b.data() + 112);
    e->xform[0] = e->xform[5] = e->xform[10] = 1.f;
    e->shape = OSK_PSYS_SHAPE_SPHERE;
    e->dims[0] = 16.f;
    e->max_particles = 64;
    e->speed = speed, e->speed_var = 10.f, e->decl_var = 0.3f;
    e->radius = radius, e->life = 3.f, e->life_var = 0.2f;
    e->birth_rate = birth;
    e->flags = flags;
    for (int k = 0; k < 4; k++) e->color0[k] = 1.f;
    e->sphere[2] = 100.f, e->sphere[3] = 200.f;
    OskMaterial *m = (OskMaterial *)(b.data() + 576);
    m->flags = OSK_MAT_EFFECT;
    return b;
}

static int always_enabled(u32, u32) { return 1; }

// Many particles of a strip: their ribbons are more than one emitter's memory holds (2048 vertices, 6144 indices).
static void ribbon_overflow() {
    std::vector<u8> pl = make_payload(OSK_PSYS_F_STRIP, 600.f, 0.5f, 30.f);
    ((OskPsysEmitter *)(pl.data() + 112))->turbulence = 20000.f; // (what flies straight on needs few points)
    TCHECK(osk_particles_menu_init(pl.data(), (u32)pl.size()) == OSK_OK);
    const f32 w[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    OskFrameView v = make_view(0, -3000, 100, 1.5707963f, 0);
    OskDrawItem items[16];
    OskDrawList dl{};
    dl.items = items, dl.capacity = 16;
    u32 drawn_max = 0;
    g_guard_hit = 0;
    for (int f = 0; f < 90; f++) {
        osk_frame_next();
        dl.count = 0;
        osk_particles_menu_frame(kKey, w, 1.f, 1.f, 1.f / 60.f, &v, &dl);
        for (u32 i = 0; i < dl.count; i++)
            if (dl.items[i].particles) {
                const OskParticleDraw *pd = dl.items[i].particles;
                TCHECK(!pd->inst && pd->verts && pd->nverts <= 2048u && pd->nidx <= 6144u && pd->nidx % 3u == 0u);
                for (u32 k = 0; k < pd->nidx; k++) TCHECK(pd->idx[k] < pd->nverts);
                if (pd->nverts > drawn_max) drawn_max = pd->nverts;
            }
        osk_res_update();
    }
    osk_frame_next();
    TCHECK(drawn_max > 2000u); // it did fill
    TCHECK(!g_guard_hit);
    std::printf("ribbon: drawn max %u, guard %s\n", drawn_max, g_guard_hit ? "HIT" : "intact");
    osk_particles_menu_shutdown();
}

static u32 max_alpha(const OskDrawList &dl) {
    u32 a = 0;
    for (u32 i = 0; i < dl.count; i++) {
        const OskParticleDraw *pd = dl.items[i].particles;
        if (!pd) continue;
        const u8 *inst = (const u8 *)pd->inst;
        for (u32 q = 0; q < pd->count; q++) a = inst[q * 32 + 19] > a ? inst[q * 32 + 19] : a; // col[3]
    }
    return a;
}

// The menu fades its model in and out with the same mesh key: the alpha must follow.
static void menu_alpha_follows() {
    std::vector<u8> pl = make_payload(0, 40.f, 8.f, 20.f);
    TCHECK(osk_particles_menu_init(pl.data(), (u32)pl.size()) == OSK_OK);
    const f32 w[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    OskFrameView v = make_view(0, -600, 100, 1.5707963f, 0);
    OskDrawItem items[16];
    OskDrawList dl{};
    dl.items = items, dl.capacity = 16;
    u32 a_full = 0, a_faded = 0;
    for (int f = 0; f < 30; f++) {
        osk_frame_next();
        dl.count = 0;
        osk_particles_menu_frame(kKey, w, 1.f, 1.f, 1.f / 30.f, &v, &dl);
        a_full = max_alpha(dl);
        osk_res_update();
    }
    for (int f = 0; f < 3; f++) {
        osk_frame_next();
        dl.count = 0;
        osk_particles_menu_frame(kKey, w, 1.f, 0.25f, 1.f / 30.f, &v, &dl);
        a_faded = max_alpha(dl);
        osk_res_update();
    }
    TCHECK(a_full > 200u);
    TCHECK(a_faded > 0u && a_faded <= 70u);
    std::printf("menu alpha: full %u faded %u\n", a_full, a_faded);
    osk_particles_menu_shutdown();
}

// An impact of 0.1 s: one slow frame may be longer than that, and it shows something all the same.
static void short_life_slow_frame() {
    std::vector<u8> pl = make_payload(0, 40.f, 8.f, 30.f);
    OskParticlesConfig c;
    osk_particles_default_config(&c);
    TCHECK(osk_particles_init(&c, pl.data(), (u32)pl.size()) == OSK_OK);
    const f32 w[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    OskFrameView v = make_view(0, -600, 100, 1.5707963f, 0);
    OskDrawItem items[16];
    OskDrawList dl{};
    dl.items = items, dl.capacity = 16;
    const OskFxId id = osk_particles_fx_start(kKey, w, 0.1f);
    TCHECK(id);
    u32 births = 0;
    for (int f = 0; f < 4; f++) {
        osk_frame_next();
        dl.count = 0;
        osk_particles_frame(0.4f, &v, &dl);
        births += osk_particles_stats()->births;
        osk_res_update();
    }
    TCHECK(births >= 1 && births <= 3); // 0.1 s of 30 a second at most
    std::printf("short life: %u births\n", births);
    osk_particles_shutdown();
}

// A ribbon whose particle hardly moves, pushed about at random: its bits must not lie all ways (a star).
static void ribbon_turns_little() {
    std::vector<u8> pl = make_payload(OSK_PSYS_F_STRIP, 0.f, 10.f, 5.f);
    OskPsysEmitter *e = (OskPsysEmitter *)(pl.data() + 112);
    e->speed_var = 0.f, e->turbulence = 900.f;
    TCHECK(osk_particles_menu_init(pl.data(), (u32)pl.size()) == OSK_OK);
    const f32 w[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    OskFrameView v = make_view(0, -600, 100, 1.5707963f, 0);
    OskDrawItem items[16];
    OskDrawList dl{};
    dl.items = items, dl.capacity = 16;
    u32 seen = 0, back = 0;
    for (int f = 0; f < 60; f++) {
        osk_frame_next();
        dl.count = 0;
        osk_particles_menu_frame(kKey, w, 1.f, 1.f, 1.f / 60.f, &v, &dl);
        for (u32 i = 0; i < dl.count; i++) {
            const OskParticleDraw *pd = dl.items[i].particles;
            if (!pd || !pd->verts) continue;
            const OskSynthVert *q = (const OskSynthVert *)pd->verts;
            for (u32 t = 0; t + 5 < pd->nidx; t += 6) { // w w+1 v v w+1 v+1
                const OskSynthVert *a = q + pd->idx[t], *b = q + pd->idx[t + 2];
                f32 dot = 0.f;
                for (int k = 0; k < 3; k++) dot += (f32)(a[0].pos[k] - a[1].pos[k]) * (f32)(b[0].pos[k] - b[1].pos[k]);
                seen++, back += dot < 0.f;
            }
        }
        osk_res_update();
    }
    TCHECK(seen > 1000u);
    TCHECK(back == 0u);
    std::printf("ribbon: %u bits, %u turned round\n", seen, back);
    osk_particles_menu_shutdown();
}

int main() {
    osk_frame_init(nullptr, 0);
    MockGpu gpu;
    OskResConfig rc;
    osk_res_default_config(&rc);
    rc.gpu = &gpu.api;
    rc.max_resources = 64;
    TCHECK(osk_res_init(&rc) == OSK_OK);
    osk_particles_set_enable_query(always_enabled);

    short_life_slow_frame();
    ribbon_overflow();
    ribbon_turns_little();
    menu_alpha_follows();

    osk_res_update();
    osk_res_shutdown();
    TCHECK(gpu.errors == 0);
    osk_frame_shutdown();
    std::printf(g_fail ? "test_world_fx_particles: FAILED\n" : "test_world_fx_particles: ok\n");
    return g_fail;
}
