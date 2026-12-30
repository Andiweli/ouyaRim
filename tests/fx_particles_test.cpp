// T-PARTICLES: engine/fx particle runtime on a synthetic OSPS payload, residency on a mock GPU (asset_mock_gpu.h):
// validation, activation radius, simulation, draw items (OSK_SYNTH_PARTICLE material mesh, instances), fill budget,
// determinism, A/B switch, cell unload.
#include "asset_mock_gpu.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

extern "C" {
#include <osk/particles.h>
#include <osk/hash.h>
#include <osk/mesh.h>
#include "core/frame.h"
#include "fx/particles.h"
#include "world/world.h"
}
#include "world_view_util.h"

static int g_fail = 0;
#define TCHECK(c)                                                                 \
    do {                                                                         \
        if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); g_fail = 1; } \
    } while (0)

static const u32 kBase = 0x00012345u;

// header 64 | set 32 @64 | base 8 @96 (pad to 112) | emitter 464 @112 | material 112 @576 | end 688
static std::vector<u8> make_payload(f32 birth_rate, f32 radius) {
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
    s->mesh_key = 0x1234;
    s->emitter_count = 1;
    s->sphere[2] = 100.f, s->sphere[3] = 200.f;
    OskPsysBase *bs = (OskPsysBase *)(b.data() + 96);
    bs->form_id = kBase;
    OskPsysEmitter *e = (OskPsysEmitter *)(b.data() + 112);
    e->xform[0] = e->xform[5] = e->xform[10] = 1.f;
    e->shape = OSK_PSYS_SHAPE_SPHERE;
    e->dims[0] = 16.f;
    e->max_particles = 64;
    e->speed = 40.f, e->speed_var = 10.f, e->decl_var = 0.3f;
    e->radius = radius, e->life = 2.f, e->life_var = 0.5f;
    e->birth_rate = birth_rate;
    for (int k = 0; k < 4; k++) e->color0[k] = 1.f;
    e->gravity[2] = 20.f;
    e->drag = 0.02f;
    e->sphere[2] = 100.f, e->sphere[3] = 200.f;
    OskMaterial *m = (OskMaterial *)(b.data() + 576);
    m->flags = OSK_MAT_EFFECT;
    return b;
}

struct Run {
    u32 live = 0, births = 0, active = 0, visible = 0, drawn_max = 0, shrunk = 0;
    f32 est = 0.f;
};

static OskCellRef make_ref(f32 x, f32 y, f32 z) {
    OskCellRef r;
    std::memset(&r, 0, sizeof r);
    r.form_id = 0x000ABCDEu;
    r.base_form_id = kBase;
    r.mesh_index = 0xFFFF;
    r.scale = 1.f;
    r.world[0] = r.world[5] = r.world[10] = 1.f;
    r.world[3] = x, r.world[7] = y, r.world[11] = z;
    return r;
}

static int always_enabled(u32, u32) { return 1; }

static Run simulate(const std::vector<u8> &pl, const OskParticlesConfig &cfg, int frames, f32 cam_y, int fire = 0) {
    Run out;
    TCHECK(osk_particles_init(&cfg, pl.data(), (u32)pl.size()) == OSK_OK);
    OskCellRef ref = make_ref(0, 0, 0);
    OskWorldCell cell;
    std::memset(&cell, 0, sizeof cell);
    cell.id = 7, cell.form_id = 0x1000, cell.refs = &ref, cell.ref_count = 1;
    osk_particles_cell_event(OSK_WORLD_CELL_READY, &cell);
    OskFrameView v = make_view(0, cam_y, 100, 1.5707963f, 0); // looking +Y at the emitter
    OskDrawItem items[16];
    OskDrawList dl = {items, 0, 16};
    for (int f = 0; f < frames; f++) {
        osk_frame_next();
        dl.count = 0;
        osk_particles_frame(1.f / 30.f, &v, &dl);
        const OskParticlesStats *st = osk_particles_stats();
        out.births += st->births;
        if (cfg.fill_budget_px > 0.f && !fire) TCHECK(st->est_px <= cfg.fill_budget_px * 1.0001f);
        TCHECK(st->live <= cfg.max_per_emitter);
        TCHECK(dl.count == st->draws);
        u32 drawn = 0;
        for (u32 i = 0; i < dl.count; i++) {
            const OskDrawItem &it = dl.items[i];
            TCHECK(it.pass == OSK_PASS_TRANSLUCENT && it.world == nullptr && it.mesh != 0 && it.particles);
            if (it.particles) {
                drawn += it.particles->count;
                const f32 *inst = (const f32 *)it.particles->inst; // pos[3], half
                for (u32 q = 0; q < it.particles->count; q++) TCHECK(inst[q * 8 + 3] > 0.f);
            }
        }
        TCHECK(drawn == st->drawn);
        out.drawn_max = drawn > out.drawn_max ? drawn : out.drawn_max;
        osk_res_update();
    }
    const OskParticlesStats *st = osk_particles_stats();
    TCHECK(st->candidates == 1);
    out.live = st->live, out.active = st->active, out.visible = st->visible, out.est = st->est_px, out.shrunk = st->shrunk;
    return out;
}

int main() {
    static u8 fmem[4 << 20];
    osk_frame_init(fmem, sizeof fmem);
    MockGpu gpu;
    OskResConfig rc;
    osk_res_default_config(&rc);
    rc.gpu = &gpu.api;
    rc.max_resources = 64;
    TCHECK(osk_res_init(&rc) == OSK_OK);

    // validation
    std::vector<u8> good = make_payload(20.f, 8.f);
    TCHECK(osk_particles_validate(good.data(), (u32)good.size()) == nullptr);
    TCHECK(osk_particles_validate(good.data(), 600) != nullptr); // truncated (material section out of range)
    {
        std::vector<u8> bad = good;
        ((OskPsysHeader *)bad.data())->magic = 0;
        TCHECK(osk_particles_validate(bad.data(), (u32)bad.size()) != nullptr);
        bad = good;
        ((OskPsysEmitter *)(bad.data() + 112))->material = 1;
        TCHECK(osk_particles_validate(bad.data(), (u32)bad.size()) != nullptr);
        bad = good;
        ((OskPsysHeader *)bad.data())->emitter_offset = 120; // misaligned
        TCHECK(osk_particles_validate(bad.data(), (u32)bad.size()) != nullptr);
        bad = good;
        ((OskPsysEmitter *)(bad.data() + 112))->life = 0.f;
        TCHECK(osk_particles_validate(bad.data(), (u32)bad.size()) != nullptr);
        TCHECK(osk_particles_init(nullptr, bad.data(), (u32)bad.size()) == OSK_ERR_FORMAT);
    }

    osk_particles_set_enable_query(always_enabled); // no world open: every candidate counts as enabled
    OskParticlesConfig cfg;
    osk_particles_default_config(&cfg);
    cfg.par_min = 0; // no job workers in this test

    // in range: the emitter activates (prewarmed), births, stays under its cap
    Run a = simulate(good, cfg, 90, -600.f);
    TCHECK(a.active == 1);
    TCHECK(a.visible == 1);
    TCHECK(a.births > 0);
    TCHECK(a.live > 10 && a.live <= 64);
    TCHECK(a.est > 0.f);
    TCHECK(a.drawn_max > 0);
    std::printf("in range: live %u births %u drawn max %u est %.0f px\n", a.live, a.births, a.drawn_max, (double)a.est);

    // determinism: same inputs, same population
    Run a2 = simulate(good, cfg, 90, -600.f);
    TCHECK(a2.live == a.live && a2.births == a.births);

    // out of the activation radius: no emitter
    Run far = simulate(good, cfg, 30, -20000.f);
    TCHECK(far.active == 0 && far.live == 0);

    // fill budget: huge particles near the camera (no cap: the unbudgeted cost), then a budget of 50 % (the batch is
    // thinned to fit), of 10 % (thinned) and of 1 % (less than 3 % fits: dropped)
    std::vector<u8> big = make_payload(20.f, 400.f);
    Run bu = simulate(big, cfg, 60, -500.f);
    TCHECK(bu.est > 0.f && bu.shrunk == 0);
    OskParticlesConfig cb = cfg;
    cb.fill_budget_px = 0.5f * bu.est;
    Run bh = simulate(big, cb, 60, -500.f);
    TCHECK(bh.shrunk == 1 && bh.est <= cb.fill_budget_px * 1.0001f && bh.est > 0.f);
    cb.fill_budget_px = 0.1f * bu.est;
    Run bt = simulate(big, cb, 60, -500.f);
    TCHECK(bt.shrunk == 1 && bt.est <= cb.fill_budget_px * 1.0001f && bt.est > 0.f);
    // a torch's flame is blended like smoke, told by its palette: it gets smaller, never goes; the same sprite with
    // smoke's palette, or lit by the weather, goes
    std::vector<std::vector<u8>> kept; // the engine reads a payload until the next one
    kept.reserve(8);
    const auto blended = [&](const char *palette, u32 more) {
        kept.push_back(big);
        std::vector<u8> &p = kept.back();
        OskMaterial *m = (OskMaterial *)(p.data() + 576);
        m->flags = OSK_MAT_EFFECT | OSK_MAT_ALPHA_BLEND | OSK_MAT_PALETTE_COLOR | OSK_MAT_PALETTE_ALPHA | more;
        m->blend_src = 6, m->blend_dst = 7;
        m->env_mask_key = osk_path_key(palette);
        OskParticlesConfig c = cfg;
        c.fill_budget_px = 0.01f * bu.est;
        return simulate(p, c, 60, -500.f, 1).est;
    };
    for (const char *f : {"gradflame01", "gradfireexplosion", "gradpurpleflame01", "gradbluefirestream04"})
        {
        const f32 est = blended((std::string("textures/effects/gradients/") + f + ".dds").c_str(), 0);
        std::printf("%s: %.0f px\n", f, (double)est);
        TCHECK(est > 0.f && est < bu.est);
    }
    TCHECK(blended("textures/effects/gradients/gradsteamthick_grayfire.dds", 0) == 0.f);
    TCHECK(blended("textures/effects/gradients/gradsplash.dds", 0) == 0.f);
    TCHECK(blended("textures/effects/gradients/gradflame01.dds", OSK_MAT_EFFECT_LIT) == 0.f);
    cb.fill_budget_px = 0.01f * bu.est;
    Run bd = simulate(big, cb, 60, -500.f);
    TCHECK(bd.est == 0.f);
    std::printf("budget: none %.0f px, 50%% -> %.0f px (shrunk %u), 1%% -> %.0f px (dropped)\n", (double)bu.est,
                (double)bh.est, bh.shrunk, (double)bd.est);

    // A/B switch: off frees every slot, on reactivates
    osk_particles_set_enabled(0);
    {
        OskFrameView v = make_view(0, -500, 100, 1.5707963f, 0);
        OskDrawItem items[4];
        OskDrawList dl = {items, 0, 4};
        osk_particles_frame(1.f / 30.f, &v, &dl);
        TCHECK(osk_particles_stats()->live == 0 && osk_particles_stats()->active == 0 && dl.count == 0);
        osk_particles_set_enabled(1);
        osk_frame_next();
        osk_particles_frame(1.f / 30.f, &v, &dl);
        TCHECK(osk_particles_stats()->active == 1);
    }

    // cell unload removes the candidate and its emitters
    {
        OskCellRef ref = make_ref(0, 0, 0);
        OskWorldCell cell;
        std::memset(&cell, 0, sizeof cell);
        cell.id = 7, cell.refs = &ref, cell.ref_count = 1;
        osk_particles_cell_event(OSK_WORLD_CELL_UNLOADING, &cell);
        OskFrameView v = make_view(0, -500, 100, 1.5707963f, 0);
        OskDrawItem items[4];
        OskDrawList dl = {items, 0, 4};
        osk_frame_next();
        osk_particles_frame(1.f / 30.f, &v, &dl);
        TCHECK(osk_particles_stats()->candidates == 0 && osk_particles_stats()->active == 0);
    }
    // issue #4: a gameplay effect: starts at once, moves, stops its births after `duration`, goes once its particles died
    {
        TCHECK(osk_particles_fx_has(0x1234) && !osk_particles_fx_has(0x9999));
        TCHECK(osk_particles_fx_start(0x9999, nullptr, 1.f) == 0);
        f32 w[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
        OskFxId id = osk_particles_fx_start(0x1234, w, 0.5f);
        TCHECK(id != 0 && osk_particles_fx_alive(id));
        OskFrameView v = make_view(0, -500, 100, 1.5707963f, 0);
        OskDrawItem items[4];
        OskDrawList dl = {items, 0, 4};
        u32 live_max = 0, drawn = 0;
        for (int f = 0; f < 30; f++) { // 1 s: births for 0.5 s, then none
            osk_frame_next();
            dl.count = 0;
            if (f == 5) w[3] = 50.f, osk_particles_fx_move(id, w);
            osk_particles_frame(1.f / 30.f, &v, &dl);
            const OskParticlesStats *st = osk_particles_stats();
            live_max = st->live > live_max ? st->live : live_max;
            drawn += st->drawn;
            if (f >= 20) TCHECK(st->births == 0);
            osk_res_update();
        }
        TCHECK(live_max > 0 && drawn > 0 && osk_particles_fx_alive(id));
        for (int f = 0; f < 120 && osk_particles_fx_alive(id); f++) { // life 2 +- 0.5 s
            osk_frame_next();
            dl.count = 0;
            osk_particles_frame(1.f / 30.f, &v, &dl);
            osk_res_update();
        }
        TCHECK(!osk_particles_fx_alive(id) && osk_particles_stats()->candidates == 0);
        OskFxId id2 = osk_particles_fx_start(0x1234, w, 0.f); // until stopped
        osk_frame_next();
        osk_particles_frame(1.f / 30.f, &v, &dl);
        osk_particles_fx_stop(id2);
        for (int f = 0; f < 120 && osk_particles_fx_alive(id2); f++) {
            osk_frame_next();
            osk_particles_frame(1.f / 30.f, &v, &dl);
        }
        TCHECK(id2 != id && !osk_particles_fx_alive(id2));
        std::printf("fx: live max %u, drawn %u\n", live_max, drawn);
    }
    osk_particles_shutdown();
    // a clip of the model by name: how much it emits, how large, and where; particles of its own space go along with it
    {
        std::vector<u8> b = make_payload(30.f, 4.f);
        OskPsysEmitter *e = (OskPsysEmitter *)(b.data() + 112);
        e->speed = e->speed_var = e->gravity[2] = e->drag = e->dims[0] = 0.f;
        OskPsysMore m = {};
        const f32 keys[][2] = {{0.f, 0.f}, {0.f, 90.f}, {0.f, 9.f}, {0.f, 0.f}, {1.f, 60.f}};
        const OskPsysClip clips[] = {{0, 0x11, 0, 0, 1, 0, 0, 1.f, 0.f, 1.f, 0}, {0, 0x22, 1, 0, 1, 2, 0, 1.f, 0.f, 1.f, 0}};
        const OskPsysDrive drives[] = {{0, 0x22, 2, 1, OSK_PSYS_DRIVE_RADIUS, {0, 0}}, {0, 0x22, 3, 2, OSK_PSYS_DRIVE_Z, {0, 0}}};
        auto put = [&](const void *d, size_t n) { while (b.size() & 15u) b.push_back(0); const u32 o = (u32)b.size(); b.insert(b.end(), (const u8 *)d, (const u8 *)d + n); return o; };
        m.clip_count = 2, m.clip_offset = put(clips, sizeof clips);
        m.drive_count = 2, m.drive_offset = put(drives, sizeof drives);
        m.key_count = 5, m.key_offset = put(keys, sizeof keys);
        m.force_offset = m.key_offset;
        const u32 at = put(&m, sizeof m);
        ((OskPsysHeader *)b.data())->more_offset = at;
        OskParticlesConfig cfg;
        osk_particles_default_config(&cfg);
        TCHECK(osk_particles_init(&cfg, b.data(), (u32)b.size()) == OSK_OK);
        f32 w[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
        const OskFxId id = osk_particles_fx_start(0x1234, w, 0.f);
        OskFrameView v = make_view(0, -500, 0, 1.5707963f, 0);
        OskDrawItem items[4];
        OskDrawList dl = {items, 0, 4};
        u32 births = 0;
        auto run = [&](u32 clip, f32 t0, int n) {
            births = 0;
            for (int f = 0; f < n; f++) {
                osk_particles_fx_clip(id, clip, t0 + (f32)f / 30.f);
                osk_frame_next();
                dl.count = 0;
                osk_particles_frame(1.f / 30.f, &v, &dl);
                births += osk_particles_stats()->births;
                osk_res_update();
            }
        };
        run(0x11, 0.f, 30);
        TCHECK(births == 0);
        run(0x22, 0.f, 15);
        TCHECK(births >= 40 && births <= 46);
        TCHECK(dl.count == 1);
        const f32 *inst = (const f32 *)dl.items[0].particles->inst;
        f32 top = 0.f, low = 100.f;
        for (u32 q = 0; q < dl.items[0].particles->count; q++) {
            TCHECK(std::fabs(inst[q * 8 + 3] - inst[3]) < 1e-3f && std::fabs(inst[q * 8]) < 1e-3f);
            top = std::fmax(top, inst[q * 8 + 2]), low = std::fmin(low, inst[q * 8 + 2]);
        }
        TCHECK(top > 26.f && top < 29.f && low < 2.f); // it had risen to 28
        const f32 large = inst[3];
        w[3] = 200.f;
        osk_particles_fx_move(id, w);
        run(0x11, 0.f, 1); // nothing new
        TCHECK(dl.count == 1 && std::fabs(((const f32 *)dl.items[0].particles->inst)[0] - 200.f) < 1e-2f);
        std::printf("clip: births %u, top %.1f, half %.2f\n", births, (double)top, (double)large);
        ((OskPsysMore *)(b.data() + at))->drive_count = 99;
        TCHECK(osk_particles_validate(b.data(), (u32)b.size()) != nullptr);
        osk_particles_shutdown(); // (while its data is there)
    }
    // an explosion: its emitter rides on a loose ball, grows and turns by its sequence, and has more particles than a placed one may
    {
        std::vector<u8> b = make_payload(0.f, 2.f);
        ((OskPsysSet *)(b.data() + 64))->flags = (u16)(30u << OSK_PSYS_SET_LASTS_SHIFT);
        OskPsysEmitter *e = (OskPsysEmitter *)(b.data() + 112);
        e->speed = e->speed_var = e->gravity[2] = e->drag = 0.f, e->max_particles = 200, e->life = 3.f, e->life_var = 0.f;
        e->shape = OSK_PSYS_SHAPE_BOX, e->dims[0] = 20.f, e->dims[1] = 0.f, e->dims[2] = 0.f; // a line along x, 10 to each side
        const u32 kName = 0x33;
        OskPsysMore m = {};
        const f32 keys[][2] = {{0.f, 200.f}, {0.f, 0.f}, {0.f, 5.f}}; // rate; TURN's 1st column goes to y, x 5
        const OskPsysClip clips[] = {{0, kName, 0, 0, 1, 2, 0, 1.f, 0.f, 1.f, 0}};
        const OskPsysDrive drives[] = {{0, kName, 1, 1, OSK_PSYS_DRIVE_TURN, {0, 0}}, {0, kName, 2, 1, OSK_PSYS_DRIVE_TURN + 3, {0, 0}}};
        OskPsysForce ball = {};
        ball.kind = OSK_PSYS_BALL, ball.fade = 4, ball.center[2] = 50.f, ball.strength = 7.f, ball.decay = 2.f, ball.falloff = 0.4f, ball.axis[0] = 0.5f;
        auto put = [&](const void *d, size_t n) { while (b.size() & 15u) b.push_back(0); const u32 o = (u32)b.size(); b.insert(b.end(), (const u8 *)d, (const u8 *)d + n); return o; };
        m.clip_count = 1, m.clip_offset = put(clips, sizeof clips);
        m.drive_count = 2, m.drive_offset = put(drives, sizeof drives);
        m.key_count = 3, m.key_offset = put(keys, sizeof keys);
        m.force_count = 1, m.force_offset = put(&ball, sizeof ball);
        const u32 at = put(&m, sizeof m);
        ((OskPsysHeader *)b.data())->more_offset = at;
        OskParticlesConfig cfg;
        osk_particles_default_config(&cfg);
        TCHECK(osk_particles_init(&cfg, b.data(), (u32)b.size()) == OSK_OK);
        TCHECK(std::fabs(osk_particles_fx_lasts(0x1234) - 3.f) < 1e-3f && osk_particles_fx_lasts(0x9999) == 0.f);
        OskFxBall got[2];
        TCHECK(osk_particles_fx_balls(0x9999, got, 2) == 0 && osk_particles_fx_balls(0x1234, got, 2) == 1);
        TCHECK(got[0].number == 4 && got[0].at[2] == 50.f && got[0].radius == 7.f && got[0].mass == 2.f && got[0].restitution == 0.4f && got[0].friction == 0.5f);
        const f32 w[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
        const OskFxId id = osk_particles_fx_start(0x1234, w, 0.f);
        OskFrameView v = make_view(0, -500, 0, 1.5707963f, 0);
        OskDrawItem items[4];
        OskDrawList dl = {items, 0, 4};
        f32 lo[3], hi[3];
        u32 n = 0;
        auto frame = [&](f32 t) {
            osk_particles_fx_clip(id, kName, t);
            osk_frame_next();
            dl.count = 0;
            osk_particles_frame(1.f / 30.f, &v, &dl);
            osk_res_update();
            n = 0;
            for (int k = 0; k < 3; k++) lo[k] = 1e9f, hi[k] = -1e9f;
            for (u32 i = 0; i < dl.count; i++)
                for (u32 q = 0; q < dl.items[i].particles->count; q++, n++)
                    for (int k = 0; k < 3; k++) {
                        const f32 x = ((const f32 *)dl.items[i].particles->inst)[q * 8 + (u32)k];
                        lo[k] = std::fmin(lo[k], x), hi[k] = std::fmax(hi[k], x);
                    }
        };
        for (int f = 0; f < 28; f++) frame((f32)f / 30.f);
        std::printf("explosion: %u particles, x %.1f..%.1f y %.1f..%.1f\n", n, (double)lo[0], (double)hi[0], (double)lo[1], (double)hi[1]);
        TCHECK(n > 150 && n <= 200);                            // a swarm: not only as many as a placed emitter has
        TCHECK(lo[0] > -0.01f && hi[0] < 0.01f);                 // turned out of x ...
        TCHECK(lo[1] < -40.f && hi[1] > 40.f && hi[1] < 50.01f); // ... into y, five times as long
        const f32 off[3] = {0.f, 0.f, 80.f};
        osk_particles_fx_ball(id, 3, off); // another ball
        frame(0.95f);
        TCHECK(hi[2] < 0.01f);
        osk_particles_fx_ball(id, 4, off);
        frame(0.96f);
        TCHECK(lo[2] > 79.9f && hi[2] < 80.1f);
        osk_particles_shutdown(); // (while its data is there)
    }
    osk_res_update();
    osk_res_shutdown();
    TCHECK(gpu.errors == 0);
    osk_frame_shutdown();
    std::printf(g_fail ? "test_fx_particles: FAILED\n" : "test_fx_particles: ok\n");
    return g_fail;
}
