// Every place in the game, looked at and walked through (scripts/world_sweep.py runs it, two processes side by side, and
// starts it again after a crash). It stands on the in-game harness: the whole game on the converted data, moved with the pad.
//
//   world_sweep --data DIR --places FILE [--only checks] [--save FILE: a game past the opening]
//
// FILE, one place after another:
//   I <cell> <x> <y> <z> <heading> <editor id>     an interior and where one comes in (N: no way in, x y z is its middle)
//   M <world> <x> <y> <z> <heading> <name>         a map marker's place in the open
//   T <ref> <kind>                                 of the place above: plate, web (it breaks), item (it is taken)
// It prints "@@ BEGIN <n>" / "@@ END <n> ms" around each place and one line a problem:
//   PROBLEM <tab> kind <tab> place <tab> ref <tab> x y z <tab> what was seen
// The checks: floor (a hole under the navmesh), spawn (who is placed in the air or in a wall), island (the ways in are not
// joined), wake (an enemy in plain view that does not mind), talk (everybody answers, merchants sell), use (doors, levers, chains), take (containers, things),
// step (one can walk from where he arrives), auto (doors that open by themselves), trap (plates and what breaks), walk (from the entrance to everywhere, with the stick), door (through the load doors and back).
#include "ingame_harness.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <map>
#include <queue>
#include <set>
#include <sstream>
#include <unistd.h>

extern "C" {
#include "app/app_magic.h"
#include "app/app_physics.h"
#include "asset/pak.h"
#include "game/collision.h"
#include "inventory/inventory.h"
#include "save/save.h"
#include "game/player.h"
#include <osk/actors.h>
#include <osk/mesh.h>
#include <osk/navmesh.h>
#include <osk/records.h>
#include <osk/records_parity.h>
#include "game/rec_lookup.h"
}

struct Thing { u32 ref; std::string kind; };
struct Place { bool inside, sealed; u32 form; IgV3 at; f32 heading; std::string name; std::vector<Thing> things; };
static Place *P;
static std::string s_only;
static bool wants(const char *check) { return s_only.empty() || ("," + s_only + ",").find("," + std::string(check) + ",") != std::string::npos; }
static u32 s_found;
static void problem(const char *kind, u32 ref, IgV3 at, const char *fmt, ...) __attribute__((format(printf, 4, 5)));
static void problem(const char *kind, u32 ref, IgV3 at, const char *fmt, ...) {
    char t[600];
    va_list a;
    va_start(a, fmt);
    std::vsnprintf(t, sizeof t, fmt, a);
    va_end(a);
    s_found++;
    std::printf("PROBLEM\t%s\t%s\t%08X\t%.0f %.0f %.0f\t%s\n", kind, P->name.c_str(), ref, (double)at.x, (double)at.y, (double)at.z, t);
    std::fflush(stdout);
}

// ---------------------------------------------------------------- what is solid
static OskCapsule s_cap;
static f32 floor_under(IgV3 p, f32 up, f32 down, u32 *owner = nullptr) { // its height, -1e9 none
    const f32 o[3] = {p.x, p.y, p.z + up}, d[3] = {0.f, 0.f, -1.f};
    OskRayHit h;
    if (!osk_collision_raycast(osk_app_collision(), o, d, up + down, &h)) return -1e9f;
    if (owner) *owner = h.owner;
    return o[2] - h.distance;
}
static u32 owner_ref(u32 owner, u32 *base = nullptr) {
    if (owner == OSK_COL_OWNER_NONE) return 0;
    const OskWorldCell *c = osk_world_cell(owner >> 16);
    const u32 i = owner & 0xFFFFu;
    if (!c || i >= c->ref_count) return 0;
    if (base) *base = c->refs[i].base_form_id;
    return c->refs[i].form_id;
}
static u32 blocker(IgV3 from, IgV3 to, f32 *how_far) { // the first thing a person walking there runs into, at the chest and the shins
    u32 best = 0;
    *how_far = 1e9f;
    const f32 l = std::hypot(to.x - from.x, to.y - from.y);
    if (l < 1.f) return 0;
    for (f32 z : {34.f, 70.f, 110.f}) {
        const f32 feet[3] = {from.x, from.y, from.z + z - 30.f}, m[3] = {(to.x - from.x) / l * 110.f, (to.y - from.y) / l * 110.f, 0.f};
        const OskCapsule c = {s_cap.radius, 2.f * s_cap.radius};
        OskSweepHit h;
        if (osk_collision_sweep_capsule(osk_app_collision(), &c, feet, m, 0.5f, &h) && std::fabs(h.normal[2]) < 0.6f && h.t * 110.f < *how_far)
            *how_far = h.t * 110.f, best = h.terrain ? 1u : owner_ref(h.owner);
    }
    return best;
}

// ---------------------------------------------------------------- the navmesh of the loaded cells, joined
struct Tri { IgV3 v[3], mid; s32 n[3]; u16 flags; s32 island; u32 cell; };
struct NavCell { u32 world, cell; s32 first; std::vector<u8> data; };
static std::vector<Tri> s_tri;
static std::vector<NavCell> s_nav;
static std::map<u32, s32> s_door_tri; // load door -> the triangle before it
static void nav_load() {
    s_tri.clear(), s_nav.clear(), s_door_tri.clear();
    const OskWorldCell *cells[64];
    const u32 n = osk_world_ready_cells(cells, 64);
    std::map<std::pair<u32, u32>, size_t> at;
    for (u32 c = 0; c < n; c++) {
        const u32 world = cells[c]->interior ? 0 : osk_world_current_form();
        const u32 cell = cells[c]->interior ? cells[c]->form_id : osk_rec_grid_key(cells[c]->grid_x, cells[c]->grid_y);
        OskPak *pak = nullptr;
        const OskPakEntry *e = osk_assets_find(osk_nav_cell_key(world, cell), &pak);
        if (!e) continue;
        NavCell nc{world, cell, (s32)s_tri.size(), std::vector<u8>(e->size)};
        if (osk_pak_read_sync(pak, e, 0, nc.data.data(), e->size) != (s64)e->size) continue;
        const OskNavHeader *h = (const OskNavHeader *)nc.data.data();
        if (h->magic != OSK_NAV_MAGIC) continue;
        const f32(*v)[3] = (const f32(*)[3])(nc.data.data() + h->verts_offset);
        const OskNavTri *t = (const OskNavTri *)(nc.data.data() + h->tris_offset);
        for (u32 i = 0; i < h->tri_count; i++) {
            Tri k{};
            for (int j = 0; j < 3; j++) {
                k.v[j] = {v[t[i].v[j]][0], v[t[i].v[j]][1], v[t[i].v[j]][2]};
                k.mid.x += k.v[j].x / 3.f, k.mid.y += k.v[j].y / 3.f, k.mid.z += k.v[j].z / 3.f;
                k.n[j] = t[i].n[j] >= 0 ? t[i].n[j] + nc.first : t[i].n[j];
            }
            k.flags = t[i].flags, k.island = -1, k.cell = cells[c]->id;
            s_tri.push_back(k);
        }
        const OskNavDoor *d = (const OskNavDoor *)(nc.data.data() + h->doors_offset);
        for (u32 i = 0; i < h->door_count; i++)
            if (d[i].tri < h->tri_count) s_door_tri[d[i].door_ref] = (s32)d[i].tri + nc.first;
        at[{world, cell}] = s_nav.size();
        s_nav.push_back(std::move(nc));
    }
    for (size_t c = 0; c < s_nav.size(); c++) { // the edges into the next cell
        const OskNavHeader *h = (const OskNavHeader *)s_nav[c].data.data();
        const OskNavLink *l = (const OskNavLink *)(s_nav[c].data.data() + h->links_offset);
        for (u32 i = 0; i < h->tri_count; i++)
            for (s32 &e : s_tri[(size_t)s_nav[c].first + i].n) {
                if (e >= -1) continue;
                const u32 k = (u32)(-2 - e);
                e = -1;
                if (k >= h->link_count || l[k].target_tri == OSK_NAV_NONE) continue;
                const auto to = at.find({l[k].target_world, l[k].target_cell});
                if (to == at.end()) continue;
                const NavCell &nc = s_nav[to->second];
                if (l[k].target_tri < ((const OskNavHeader *)nc.data.data())->tri_count) e = nc.first + (s32)l[k].target_tri;
            }
    }
    s32 next = 0;
    std::vector<s32> todo;
    for (size_t i = 0; i < s_tri.size(); i++) {
        if (s_tri[i].island >= 0) continue;
        s_tri[i].island = next;
        todo.assign(1, (s32)i);
        while (!todo.empty()) {
            const s32 k = todo.back();
            todo.pop_back();
            for (s32 e : s_tri[(size_t)k].n)
                if (e >= 0 && s_tri[(size_t)e].island < 0) s_tri[(size_t)e].island = next, todo.push_back(e);
        }
        next++;
    }
}
static f32 cross2(IgV3 a, IgV3 b, IgV3 c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); }
static f32 area(const Tri &t) { return 0.5f * std::fabs(cross2(t.v[0], t.v[1], t.v[2])); }
static s32 tri_at(IgV3 p, f32 reach) { // the one under p, else the nearest within reach
    s32 best = -1;
    f32 bd = 1e18f;
    for (size_t i = 0; i < s_tri.size(); i++) {
        const Tri &t = s_tri[i];
        const f32 dz = std::fabs(t.mid.z - p.z);
        if (dz > 400.f) continue;
        const f32 a = cross2(t.v[0], t.v[1], p), b = cross2(t.v[1], t.v[2], p), c = cross2(t.v[2], t.v[0], p);
        const bool in = (a >= 0.f && b >= 0.f && c >= 0.f) || (a <= 0.f && b <= 0.f && c <= 0.f);
        f32 d = 0.f;
        if (!in) {
            f32 m = 1e18f;
            for (int k = 0; k < 3; k++) {
                const IgV3 u = t.v[k], w = t.v[(k + 1) % 3];
                const f32 ex = w.x - u.x, ey = w.y - u.y, l = ex * ex + ey * ey;
                const f32 s = l > 0.f ? std::fmax(0.f, std::fmin(1.f, ((p.x - u.x) * ex + (p.y - u.y) * ey) / l)) : 0.f;
                m = std::fmin(m, std::hypot(p.x - u.x - s * ex, p.y - u.y - s * ey));
            }
            d = m;
            if (d > reach) continue;
        }
        const f32 w = d + 2.f * std::fmax(0.f, dz - 40.f);
        if (w < bd) bd = w, best = (s32)i;
    }
    return best;
}
static std::vector<IgV3> way(s32 from, s32 to) { // through the middles of the edges; empty = none
    std::vector<IgV3> out;
    if (from < 0 || to < 0 || s_tri[(size_t)from].island != s_tri[(size_t)to].island) return out;
    std::vector<f32> cost(s_tri.size(), 1e18f);
    std::vector<s32> by(s_tri.size(), -1);
    std::vector<IgV3> in(s_tri.size());
    std::priority_queue<std::pair<f32, s32>, std::vector<std::pair<f32, s32>>, std::greater<>> q;
    cost[(size_t)from] = 0.f, in[(size_t)from] = s_tri[(size_t)from].mid;
    q.push({0.f, from});
    while (!q.empty()) {
        const auto [d, k] = q.top();
        q.pop();
        if (k == to) break;
        const Tri &t = s_tri[(size_t)k];
        for (int e = 0; e < 3; e++) {
            const s32 n = t.n[e];
            if (n < 0) continue;
            const IgV3 a = t.v[e], b = t.v[(e + 1) % 3], m = {(a.x + b.x) / 2, (a.y + b.y) / 2, (a.z + b.z) / 2};
            const f32 w = std::hypot(a.x - b.x, a.y - b.y); // a gap a person hardly fits through is the last resort
            const f32 step = ig_dist(in[(size_t)k], m) * (s_tri[(size_t)n].flags & OSK_NAVT_WATER ? 3.f : 1.f) + (w < 50.f ? 400.f : 0.f);
            // d may be out of date, the entry's own cost is not
            if (cost[(size_t)k] + step < cost[(size_t)n]) cost[(size_t)n] = cost[(size_t)k] + step, by[(size_t)n] = k, in[(size_t)n] = m, q.push({cost[(size_t)n], n});
        }
        (void)d;
    }
    if (from != to && by[(size_t)to] < 0) return out;
    out.push_back(s_tri[(size_t)to].mid);
    for (s32 k = to; k != from && k >= 0; k = by[(size_t)k]) out.push_back(in[(size_t)k]);
    std::reverse(out.begin(), out.end());
    std::vector<IgV3> thin; // steps of a stride at least
    for (const IgV3 &p : out)
        if (thin.empty() || ig_dist(thin.back(), p) > 24.f) thin.push_back(p);
    return thin;
}

// ---------------------------------------------------------------- helpers
static bool here() { return ig_frame()->location_form == P->form && ig_frame()->transition == OSK_APP_TRANSITION_NONE; }
static void quiet() { // whatever has come up
    if (osk_ui_box_active()) ig_box_answer(0);
    if (osk_ui_active() || osk_dialogue_active()) ig_menus_close();
}
static bool back_in() { // to where one comes in, if he is somewhere else
    quiet();
    if (osk_quest_player_controls(ig_qs()) & OSK_QCTL_MOVEMENT) ig_until(1800, [] { return !(osk_quest_player_controls(ig_qs()) & OSK_QCTL_MOVEMENT); }); // (a scene holds him: one has no other way out of it)
    if (here()) return true;
    return ig_travel(P->inside ? 0 : P->form, P->inside ? P->form : 0, P->at, P->heading, true); // (a cave's mouth beside it would take him out again)
}
template <class F> static void each_ref(F f) {
    const OskWorldCell *cells[64];
    const u32 n = osk_world_ready_cells(cells, 64);
    for (u32 c = 0; c < n; c++) {
        const f32 mx = ((f32)cells[c]->grid_x + 0.5f) * 4096.f - P->at.x, my = ((f32)cells[c]->grid_y + 0.5f) * 4096.f - P->at.y;
        if (!P->inside && (std::fabs(mx) > 4096.f || std::fabs(my) > 4096.f)) continue; // (its collision is only there round the player)
        for (u32 i = 0; i < cells[c]->ref_count; i++)
            if (osk_world_ref_enabled(cells[c]->id, i)) f(*cells[c], i, cells[c]->refs[i]);
    }
}
static void kill_foes() {
    char line[40];
    for (const OskActorState &a : ig_actors())
        if (!a.dead && osk_quest_actor_hostile_by_nature(ig_qs(), a.ref_id, a.npc_id)) {
            std::snprintf(line, sizeof line, "prid %08x", a.ref_id);
            ig_console(line);
            ig_console("kill");
        }
    ig_console("prid");
    ig_idle(10);
}

static std::vector<std::pair<u32, IgV3>> load_doors() { // the enabled ones and where one stands to use them
    std::vector<std::pair<u32, IgV3>> out;
    const OskWorldCell *cells[64];
    const u32 n = osk_world_ready_cells(cells, 64);
    for (u32 c = 0; c < n; c++)
        for (u32 i = 0; i < cells[c]->door_count; i++) {
            const OskDoorLink &d = cells[c]->doors[i];
            if (d.ref_index >= cells[c]->ref_count || !osk_world_ref_enabled(cells[c]->id, d.ref_index)) continue;
            const OskCellRef &r = cells[c]->refs[d.ref_index];
            IgV3 at = {r.pos[0], r.pos[1], r.pos[2]};
            f32 f[3];
            if (osk_quest_door_front(ig_qs(), d.ref_form_id, f)) at = {f[0], f[1], f[2]};
            if (!P->inside && (std::fabs(at.x - P->at.x) > 4000.f || std::fabs(at.y - P->at.y) > 4000.f)) continue;
            out.push_back({d.ref_form_id, at});
        }
    return out;
}

// ---------------------------------------------------------------- floor, spawn, island
struct Model { f32 lo[3], hi[3]; std::vector<std::array<f32, 9>> tri; };
static const Model &model_of(u64 mesh) { // a model's triangles, without leaves, glass and smoke
    static std::map<u64, Model> s_model;
    const auto had = s_model.find(mesh);
    if (had != s_model.end()) return had->second;
    if (s_model.size() > 400) s_model.clear();
    Model &b = s_model[mesh];
    OskPak *pak = nullptr;
    const OskPakEntry *e = osk_assets_find(mesh, &pak);
    std::vector<u8> d(e ? e->size : 0);
    if (!e || osk_pak_read_sync(pak, e, 0, d.data(), e->size) != (s64)e->size) return b;
    const OskMeshHeader *h = (const OskMeshHeader *)d.data();
    if (h->vertex_format != OSK_VF_STATIC && h->vertex_format != OSK_VF_STATIC_NM) return b;
    std::memcpy(b.lo, h->bounds_min, 12), std::memcpy(b.hi, h->bounds_max, 12);
    const OskMaterial *mt = (const OskMaterial *)(d.data() + h->material_offset);
    const OskSubmesh *sm = (const OskSubmesh *)(d.data() + h->submesh_offset);
    const u16 *ix = (const u16 *)(d.data() + h->index_offset);
    for (u32 i = 0; i < h->submesh_count; i++) {
        const OskMaterial &m = mt[sm[i].material];
        if ((m.shader_class != OSK_SHADER_LIT && m.shader_class != OSK_SHADER_LIT_NM) || m.flags & OSK_MAT_ALPHA_BLEND) continue;
        for (u32 k = 0; k + 2 < sm[i].index_count; k += 3) {
            std::array<f32, 9> t;
            for (u32 v = 0; v < 3; v++) {
                const s16 *q = (const s16 *)(d.data() + h->vertex_offset + (size_t)(sm[i].vertex_first + ix[sm[i].index_first + k + v]) * h->vertex_stride);
                for (u32 a = 0; a < 3; a++) t[v * 3 + a] = (f32)q[a] * h->pos_scale[a] + h->pos_bias[a];
            }
            b.tri.push_back(t);
        }
    }
    return b;
}
// Is there something to stand on in the picture, from 70 over p to 150 under it? What moves (a bridge drawn in) does not count.
static u32 looks_solid(IgV3 p) {
    u32 best = 0;
    each_ref([&](const OskWorldCell &c, u32, const OskCellRef &r) {
        if (best || r.flags & (OSK_REFF_ACTIVATOR | OSK_REFF_DOOR | OSK_REFF_MARKER) || r.mesh_index >= c.mesh_count) return;
        if (std::hypot(r.sphere[0] - p.x, r.sphere[1] - p.y) > r.sphere[3] || std::fabs(r.sphere[2] - p.z) > r.sphere[3] + 150.f) return;
        const f32 *m = r.world;
        const auto put = [m](const f32 *o) { return IgV3{m[0] * o[0] + m[1] * o[1] + m[2] * o[2] + m[3], m[4] * o[0] + m[5] * o[1] + m[6] * o[2] + m[7], m[8] * o[0] + m[9] * o[1] + m[10] * o[2] + m[11]}; };
        for (const auto &t : model_of(c.mesh_keys[r.mesh_index]).tri) {
            const IgV3 v[3] = {put(&t[0]), put(&t[3]), put(&t[6])};
            const f32 a = cross2(v[0], v[1], p), b = cross2(v[1], v[2], p), q = cross2(v[2], v[0], p), all = a + b + q;
            if (!((a > 0.f && b > 0.f && q > 0.f) || (a < 0.f && b < 0.f && q < 0.f))) continue;
            const f32 z = (b * v[0].z + q * v[1].z + a * v[2].z) / all;
            const f32 l = std::hypot(std::hypot((v[1].y - v[0].y) * (v[2].z - v[0].z) - (v[1].z - v[0].z) * (v[2].y - v[0].y), (v[1].z - v[0].z) * (v[2].x - v[0].x) - (v[1].x - v[0].x) * (v[2].z - v[0].z)), all);
            if (std::fabs(all) < 0.6f * l || z > p.z + 70.f || z < p.z - 150.f) continue; // (a wall, too steep)
            best = r.form_id;
            return;
        }
    });
    return best;
}
static void check_floor() {
    struct Hole { f32 area = 0.f; IgV3 at{}; f32 big = 0.f; s32 tri = -1; };
    std::vector<s32> bad(s_tri.size(), -1);
    u32 tested = 0;
    for (size_t i = 0; i < s_tri.size(); i++) {
        const Tri &t = s_tri[i];
        if (t.flags & OSK_NAVT_WATER || area(t) < 150.f) continue;
        if (!P->inside && (std::fabs(t.mid.x - P->at.x) > 4096.f || std::fabs(t.mid.y - P->at.y) > 4096.f)) continue;
        tested++;
        if (floor_under(t.mid, 70.f, 150.f) > -1e8f) continue;
        bad[i] = (s32)i;
    }
    std::set<s32> used; // the islands somebody can come to by a door
    if (const s32 t = tri_at(P->at, 200.f); t >= 0) used.insert(s_tri[(size_t)t].island);
    for (const auto &d : load_doors()) {
        const auto k = s_door_tri.find(d.first);
        if (const s32 t = k != s_door_tri.end() ? k->second : tri_at(d.second, 200.f); t >= 0) used.insert(s_tri[(size_t)t].island);
    }
    std::vector<IgV3> told;
    u32 bare = 0;
    std::vector<s32> todo;
    std::vector<bool> seen(s_tri.size());
    for (size_t i = 0; i < s_tri.size(); i++) {
        if (bad[i] < 0 || seen[i]) continue;
        Hole h;
        todo.assign(1, (s32)i), seen[i] = true;
        while (!todo.empty()) {
            const s32 k = todo.back();
            todo.pop_back();
            const f32 a = area(s_tri[(size_t)k]);
            h.area += a;
            if (a > h.big) h.big = a, h.at = s_tri[(size_t)k].mid, h.tri = k;
            for (s32 e : s_tri[(size_t)k].n)
                if (e >= 0 && bad[(size_t)e] >= 0 && !seen[(size_t)e]) seen[(size_t)e] = true, todo.push_back(e);
        }
        if (h.area < 900.f) continue; // (a crack nobody falls through)
        bool known = false; // (navmeshes lie on top of each other here and there)
        for (const IgV3 &t : told) known = known || ig_dist(t, h.at) < 8.f;
        if (known) continue;
        told.push_back(h.at);
        const f32 far_ = floor_under(h.at, 70.f, 6000.f);
        if (!P->inside && floor_under(h.at, 3000.f, -70.f) > -1e8f) continue; // (big triangles cut through the hills)
        u32 seen_as = looks_solid(h.at);
        for (int c = 0; c < 3 && seen_as; c++) { // (not just the rim of the next room's floor)
            const IgV3 v = s_tri[(size_t)h.tri].v[c], q = {h.at.x + (v.x - h.at.x) * 0.5f, h.at.y + (v.y - h.at.y) * 0.5f, h.at.z + (v.z - h.at.z) * 0.5f};
            if (floor_under(q, 70.f, 150.f) > -1e8f || !looks_solid(q)) seen_as = 0;
        }
        if (!seen_as) { bare++; continue; } // nothing is placed there: Skyrim's own navmesh hangs in the air
        problem(used.count(s_tri[i].island) ? "floor" : "floor-apart", seen_as, h.at, "one sees a floor and falls through it, %.0f square units of navmesh, %s", (double)h.area,
                far_ > -1e8f ? ("the next one " + std::to_string((int)(h.at.z - far_)) + " below").c_str() : "nothing below either");
    }
    std::printf("  floor: %u triangles, %u holes where nothing is placed\n", tested, bare);
}
static void check_spawns() {
    struct Up { u32 ref; IgV3 at; f32 over; };
    std::vector<Up> up;
    for (const OskActorState &a : ig_actors()) {
        if (a.rests || a.dragon || a.dead || osk_quest_ref_disabled(ig_qs(), a.ref_id)) continue;
        const IgV3 at = {a.pos[0], a.pos[1], a.pos[2]};
        if (!P->inside && (std::fabs(at.x - P->at.x) > 4096.f || std::fabs(at.y - P->at.y) > 4096.f)) continue;
        const f32 z = floor_under(at, 60.f, 5000.f);
        if (z < -1e8f || at.z - z > 90.f) up.push_back({a.ref_id, at, z < -1e8f ? 1e9f : at.z - z});
    }
    if (!up.empty()) ig_idle(150);
    for (const Up &u : up) { // still there after five seconds?
        OskActorState a;
        if (!osk_actors_get_loaded(u.ref, &a) || a.rests) continue;
        const IgV3 at = {a.pos[0], a.pos[1], a.pos[2]};
        const f32 z = floor_under(at, 60.f, 5000.f);
        if (z > -1e8f && at.z - z <= 90.f) continue;
        const s32 t = tri_at(at, 60.f);
        problem("spawn", u.ref, at, "%s: %s under it, %s, %s, package %08X%s", osk_quest_ref_name(ig_qs(), u.ref), z < -1e8f ? "nothing" : (std::to_string((int)(at.z - z)) + " units of air").c_str(),
                t < 0 ? "off the navmesh" : std::fabs(s_tri[(size_t)t].mid.z - at.z) < 120.f ? "on the navmesh" : "over the navmesh", ig_dist(at, u.at) > 1.f ? "moves" : "stays",
                osk_quest_ai_current_package(ig_qs(), u.ref), osk_quest_parent_only(ig_qs(), u.ref) ? ", waits for its activator" : "");
    }
    if (P->sealed) return;
    const IgV3 p = ig_player(); // and the player, where the door put him
    if (std::hypot(p.x - P->at.x, p.y - P->at.y) > 80.f || std::fabs(p.z - P->at.z) > 130.f)
        problem("arrival", 0, P->at, "who arrives here ends at %.0f %.0f %.0f", (double)p.x, (double)p.y, (double)p.z);
}
static void check_islands() {
    if (!P->inside || s_tri.empty()) return;
    std::map<s32, f32> size;
    std::map<s32, std::vector<std::pair<u32, IgV3>>> doors;
    for (const Tri &t : s_tri) size[t.island] += area(t);
    for (const auto &d : load_doors()) {
        const auto k = s_door_tri.find(d.first);
        const s32 t = k != s_door_tri.end() ? k->second : tri_at(d.second, 200.f);
        if (t < 0) problem("island", d.first, d.second, "no navmesh before this load door");
        else doors[s_tri[(size_t)t].island].push_back(d);
    }
    if (doors.size() < 2) return;
    s32 main_ = doors.begin()->first;
    for (const auto &d : doors)
        if (size[d.first] > size[main_]) main_ = d.first;
    for (const auto &d : doors)
        if (d.first != main_)
            problem("island", d.second[0].first, d.second[0].second, "this load door's navmesh (%.0f square units) is not joined to the rest (%.0f), which has %08X", (double)size[d.first],
                    (double)size[main_], doors[main_][0].first);
}

// ---------------------------------------------------------------- wake
static void check_wake() {
    int tried = 0;
    for (const OskActorState &a0 : ig_actors()) {
        OskActorState a;
        if (tried >= 40 || !here() || !osk_actors_get_loaded(a0.ref_id, &a) || a.dead || a.dragon || a.combat) continue;
        if (!osk_quest_actor_hostile_by_nature(ig_qs(), a.ref_id, a.npc_id)) continue;
        tried++;
        const IgV3 head = {a.pos[0], a.pos[1], a.pos[2] + 0.7f * (a.cap_height > 0.f ? a.cap_height : 100.f)};
        bool saw = false, woke = false;
        for (int k = 0; k < 12 && !woke && !saw; k++) { // before it first, then round it
            const f32 h = a.heading + (f32)M_PI + (f32)((k + 1) / 2) * (k & 1 ? 0.52f : -0.52f), d = k < 6 ? 260.f : 160.f;
            const IgV3 at = {a.pos[0] - std::sin(h) * d, a.pos[1] - std::cos(h) * d, a.pos[2]};
            const f32 z = floor_under(at, 80.f, 160.f);
            if (z < -1e8f || !ig_ray_clear({at.x, at.y, z + 110.f}, head)) continue;
            ig_stand({at.x, at.y, z + 6.f}, h);
            saw = true;
            for (int f = 0; f < 330 && !woke; f++) { // to and fro before it: who stands still in the dark may well stay unseen
                OskInput in{};
                in.lx = f % 40 < 20 ? 1.f : -1.f;
                ig_step(in);
                OskActorState s;
                woke = !osk_actors_get_loaded(a.ref_id, &s) || s.dead || s.combat || osk_quest_combat_target(ig_qs(), a.ref_id) != 0;
            }
        }
        if (saw && !woke) {
            osk_actors_get_loaded(a0.ref_id, &a);
            problem("wake", a.ref_id, {a.pos[0], a.pos[1], a.pos[2]}, "%s is an enemy and does nothing with the player walking before it for 11 s (rests %u, package %08X, aggro range %.0f)",
                    osk_quest_ref_name(ig_qs(), a.ref_id), a.rests, osk_quest_ai_current_package(ig_qs(), a.ref_id), (double)osk_quest_actor_aggro_range(ig_qs(), a.ref_id, a.npc_id, 1024.f));
        }
        quiet();
    }
    std::printf("  wake: %d enemies\n", tried);
}

// ---------------------------------------------------------------- talk
// Everybody here is spoken to. TALK lines in the log: who, what he greets with and what one can ask him (OSK_SWEEP_HOUR: at
// what hour). A problem: he has a name and "Talk" over him and says nothing; a choice without words or there twice; a
// merchant at his hours who does not sell, a trainer or an innkeeper whose line opens nothing.
static bool has_any(const std::string &t, std::initializer_list<const char *> parts) {
    return std::any_of(parts.begin(), parts.end(), [&](const char *p) { return t.find(p) != std::string::npos; });
}
static bool approach(u32 ref);
static bool line_opens(u32 ref, const std::string &choice, OskUiScreen screen) {
    if (!osk_dialogue_active() && !(ig_talk_to(ref) && ig_talk_choices())) return true; // (he has gone: nothing to say about it)
    if (!ig_talk_pick(choice.substr(0, 40).c_str())) return true;
    bool on = false;
    for (int i = 0; i < 60 && !on; i++) {
        if ((on = osk_ui_screen() == screen)) {
            OskMerchantInfo mi{};
            if (screen == OSK_UI_BARTER && osk_app_merchant(ref, &mi) && mi.own) {
                ig_idle(40);
                std::printf("  out of his pack, rows %.0f:", ig_movie("Menu_mc.InventoryLists_mc.ItemsListHolder.List_mc.entryList.length"));
                const OskInventory *inv = osk_loot_open(mi.chest, mi.base, OSK_CONT_KIND_CORPSE);
                for (u32 k = 0; inv && k < inv->n; k++) {
                    OskItemInfo it{};
                    osk_items_get(inv->s[k].form, &it);
                    std::printf(" %s x%d%s,", it.name, inv->s[k].count, inv->s[k].flags & OSK_INVF_EQUIPPED ? " (worn)" : "");
                }
                std::printf("\n");
            }
            break;
        }
        if (osk_dialogue_active() && !osk_dialogue_view()->speaking && osk_dialogue_view()->nchoices) break;
        i % 3 == 2 ? (void)ig_press(OSK_BTN_CROSS, 9) : (void)ig_idle(10);
    }
    ig_menus_close();
    return on;
}
// Everything he can be asked, one after another, and what comes of it (--only lines). LINE ref name asked answers what-else
static void talk_through(u32 ref, const char *name, IgV3 at) {
    std::set<std::string> asked;
    const char *stuck = nullptr;
    for (int round = 0, lost = 0; round < 60 && lost < 3 && here(); round++) {
        if (!osk_dialogue_active() && !ig_talk_to(ref)) { lost++; ig_idle(60); continue; }
        if (!ig_talk_choices(2400)) { lost++; ig_menus_close(); continue; }
        const OskDialogueView *v = osk_dialogue_view();
        std::string pick;
        for (u32 i = 0; i < v->nchoices && pick.empty(); i++) if (v->choices[i] && !asked.count(v->choices[i])) pick = v->choices[i];
        if (pick.empty()) break;
        asked.insert(pick);
        const u32 err = ig_script_stats().errors, gold = (u32)osk_inv_count(osk_inv_player(), 0xF), things = osk_inv_player()->n;
        std::string says, else_;
        if (!ig_talk_pick(pick.substr(0, 60).c_str())) { std::printf("LINE\t%08X\t%s\t%s\t(cannot be picked)\t\n", ref, name, pick.c_str()); ig_menus_close(); continue; }
        std::string last;
        for (int i = 0; i < 3600; i++) {
            v = osk_dialogue_view();
            if (osk_ui_box_active()) { else_ += " box"; (void)ig_box_answer(0); }
            if (osk_ui_active() && osk_ui_screen() != OSK_UI_NONE) { else_ += " menu " + std::to_string((int)osk_ui_screen()); break; }
            if (!osk_dialogue_active()) { else_ += " ends"; break; }
            if (v->speaking && v->line && last != v->line) last = v->line, says += (says.empty() ? "" : " / ") + last;
            if (!v->speaking && v->nchoices) break;
            if (i == 3599) stuck = "the talk does not go on";
            i % 40 == 39 ? (void)ig_press(OSK_BTN_CROSS, 2) : (void)ig_idle(1);
        }
        const OskScriptStats st = ig_script_stats();
        if (st.errors != err) else_ += " script errors " + std::to_string(st.errors - err);
        if ((u32)osk_inv_count(osk_inv_player(), 0xF) != gold) else_ += " gold " + std::to_string((s32)osk_inv_count(osk_inv_player(), 0xF) - (s32)gold);
        if (osk_inv_player()->n != things) else_ += " things " + std::to_string((s32)osk_inv_player()->n - (s32)things);
        std::printf("LINE\t%08X\t%s\t%s\t%s\t%s\n", ref, name, pick.c_str(), says.c_str(), else_.c_str());
        if (stuck) { problem("lines", ref, at, "%s, asked \"%s\": %s", name, pick.c_str(), stuck); break; }
        if (says.find('<') != std::string::npos) problem("lines", ref, at, "%s says \"%s\"", name, says.c_str());
        if (st.errors != err) problem("lines", ref, at, "%s, asked \"%s\": a script stops with an error", name, pick.c_str());
        if (osk_ui_active()) ig_menus_close();
        if (pick.find("rent") != std::string::npos && gold != (u32)osk_inv_count(osk_inv_player(), 0xF)) { // he shows the way to it (JobInnkeeperFaction; not Delphine), and one may sleep there
            ig_menus_close();
            const u32 bed = (u32)ig_var(ref, "Bed", 0);
            IgV3 b{};
            const bool known = bed && ig_ref(bed, &b);
            OskActorState h{};
            f32 near = 1e9f;
            std::string told;
            for (int i = 0; i < 90 && known && near > 350.f; i++) {
                ig_idle(30);
                const char *sub = osk_dialogue_view()->subtitle;
                if (sub && *sub && told.find(sub) == std::string::npos) told += std::string(" / ") + sub;
                if (osk_actors_get(ref, &h)) near = std::fmin(near, ig_dist(b, {h.pos[0], h.pos[1], h.pos[2]}));
            }
            ig_idle(300);
            const bool on = known && approach(bed);
            const std::string offers = ig_prompt();
            ig_notices_clear();
            if (on) ig_press(OSK_BTN_CROSS, 2), ig_until(400, [] { return osk_ui_active() || ig_notices() != "none"; });
            std::printf("  room: bed %08X, he comes within %.0f of it, says%s; offered %d \"%s\", then menu %d, \"%s\"\n", bed, (double)near, told.c_str(), on, offers.c_str(), (int)osk_ui_screen(), ig_notices().c_str());
            if (on && osk_ui_screen() != OSK_UI_WAIT) problem("lines", bed, b, "the room rented from %s: one cannot sleep in it (%s)", name, ig_notices().c_str());
            if (known && near > 600.f && osk_quest_in_faction(ig_qs(), ref, 0x5091B)) problem("lines", bed, b, "%s does not show the way to the room (%.0f)", name, (double)near);
            ig_menus_close();
        }
        if (osk_quest_actor_hostile_by_nature(ig_qs(), ref, osk_quest_ref_base(ig_qs(), ref))) break;
        OskActorState a;
        if (!osk_actors_get_loaded(ref, &a) || a.dead || a.combat) break;
    }
    ig_menus_close();
}
static void check_talk() {
    const bool all = !s_only.empty() && wants("lines"); // (long: only when asked for)
    static std::set<u32> s_met;
    const u32 GOLD = 0xF;
    osk_inv_add(osk_inv_player(), GOLD, 5000, 0);
    char cmd[64];
    std::snprintf(cmd, sizeof cmd, "set gamehour to %s", getenv("OSK_SWEEP_HOUR") ? getenv("OSK_SWEEP_HOUR") : "12");
    ig_console(cmd);
    if (!P->inside || !back_in()) ig_idle(60); // (they go about their hour)
    ig_idle(300);
    int met = 0, mute = 0;
    for (const OskActorState &a0 : ig_actors()) {
        OskActorState a;
        const std::string name = osk_quest_ref_name(ig_qs(), a0.ref_id);
        if (met >= 60 || !here() || a0.ref_id == IG_PLAYER || name.empty() || s_met.count(a0.ref_id)) continue;
        if (!osk_actors_get_loaded(a0.ref_id, &a) || a.dead || a.dragon || a.combat || osk_quest_actor_hostile_by_nature(ig_qs(), a.ref_id, a.npc_id)) continue;
        if (!P->inside && std::hypot(a.pos[0] - P->at.x, a.pos[1] - P->at.y) > 6000.f) continue;
        s_met.insert(a.ref_id);
        quiet();
        if (!ig_approach_actor(a.ref_id)) { std::printf("TALK\t%08X\t%08X\t%s\t(cannot be come near)\n", a.ref_id, a.npc_id, name.c_str()); continue; }
        if (!ig_hud_says(name.c_str())) ig_idle(20);
        const bool offered = ig_hud_says(name.c_str());
        met++;
        const bool on = ig_hud_says("Talk") && ig_talk_to(a.ref_id); // (a horse would be got on)
        const IgV3 at = {a.pos[0], a.pos[1], a.pos[2]};
        if (!on) {
            OskActorState b = a;
            osk_actors_get_loaded(a.ref_id, &b);
            const char *bark = osk_dialogue_view()->subtitle;
            std::printf("TALK\t%08X\t%08X\t%s\t(no talk) rests %u combat %u offered %d says \"%s\"\n", a.ref_id, a.npc_id, name.c_str(), b.rests, b.combat, offered, bark ? bark : "");
            mute++;
            continue;
        }
        const std::string greets = osk_dialogue_view()->line ? osk_dialogue_view()->line : "";
        std::vector<std::string> ch;
        if (getenv("OSK_SWEEP_TRACE")) for (int i = 0; i < 900 && osk_dialogue_active() && !osk_dialogue_view()->nchoices; i++) {
            const OskDialogueView *v = osk_dialogue_view();
            if (i % 15 == 0) std::printf("  %d: speaking %d voice %d/%d %.2f s turn %u \"%s\"\n", i, v->speaking, v->voice_playing, v->voice_state, (double)v->line_seconds, v->turn, v->line);
            ig_idle(1);
        }
        if (ig_talk_choices(2400)) {
            const OskDialogueView *v = osk_dialogue_view();
            for (u32 i = 0; i < v->nchoices; i++) ch.push_back(v->choices[i] ? v->choices[i] : "");
        }
        bool sold = osk_ui_screen() == OSK_UI_BARTER, sells = false, elsewhere = false, may = false; // (a camp's quartermaster shows his things at once)
        if (!sold && ch.empty()) sold = ig_until(120, [] { return osk_ui_screen() == OSK_UI_BARTER; });
        if (all) {
            std::printf("LINE\t%08X\t%s\t\t%s\t\n", a.ref_id, name.c_str(), greets.c_str());
            talk_through(a.ref_id, name.c_str(), at);
            continue;
        }
        std::printf("TALK\t%08X\t%08X\t%s\t%s\t", a.ref_id, a.npc_id, name.c_str(), greets.c_str());
        for (const std::string &c : ch) std::printf("%s | ", c.c_str());
        std::printf("\n");
        if (greets.empty() && ch.empty()) problem("talk", a.ref_id, at, "%s: the talk begins and there is not a word", name.c_str());
        if (greets.find('<') != std::string::npos) problem("talk", a.ref_id, at, "%s says \"%s\"", name.c_str(), greets.c_str());
        for (size_t i = 0; i < ch.size(); i++) {
            if (ch[i].empty() || ch[i].find('<') != std::string::npos) problem("talk", a.ref_id, at, "%s: choice %zu is \"%s\"", name.c_str(), i, ch[i].c_str());
            for (size_t j = 0; j < i; j++) if (ch[i] == ch[j]) problem("talk", a.ref_id, at, "%s: \"%s\" is there twice", name.c_str(), ch[i].c_str());
        }
        for (const std::string &c : ch) {
            if (!sold && has_any(c, {"for sale", "to sell", "you selling", "your wares", "your goods", "to trade", "to buy", "in stock", "you have available", "need some", "on the menu", "take a look at what", "looking to buy"})) sold = line_opens(a.ref_id, c, OSK_UI_BARTER), std::printf("  shop: \"%s\" %s\n", c.c_str(), sold ? "opens" : "does not open");
            if (has_any(c, {"raining", "to train", "teach me"})) if (!line_opens(a.ref_id, c, OSK_UI_TRAIN)) std::printf("  training: \"%s\" does not open\n", c.c_str());
        }
        ig_menus_close();
        const OskRecLookup *t = ui_tab("VEND");
        const double days = osk_quest_game_days(ig_qs());
        const f32 hour = (f32)((days - std::floor(days)) * 24.);
        for (u32 i = 0; t && i < t->hdr.count; i++) {
            OskMerchantInfo mi{};
            if (!osk_quest_in_faction(ig_qs(), a.ref_id, t->keys[i]) || !osk_merchant_info(t->keys[i], &mi)) continue;
            const OskRecFacx *f = osk_rec_facx(t->keys[i]);
            u32 n = 0;
            (void)osk_rec_facx_conds(t->keys[i], &n);
            IgV3 q{};
            osk_actors_get_loaded(a.ref_id, &a);
            const f32 far = f && f->loc_type == OSK_PLVD_NEAR_REF && ig_ref(f->loc_form, &q) ? ig_dist(q, {a.pos[0], a.pos[1], a.pos[2]}) : 1e9f;
            const bool there = f && (f->loc_type == OSK_PLVD_NEAR_SELF || (f->loc_type == OSK_PLVD_IN_CELL && f->loc_form == a.cell) || far < (f32)f->radius - 20.f);
            const bool out = f && ((f->loc_type == OSK_PLVD_IN_CELL && f->loc_form != a.cell) || (f->loc_type == OSK_PLVD_NEAR_REF && far > (f32)f->radius + 200.f));
            const bool open = osk_merchant_open_now(&mi, hour) != 0;
            std::printf("  merchant %08X %u..%u open %d there %d out %d (%.0f of %u) conditions %u chest %08X sold %d\n", t->keys[i], mi.start_hour, mi.end_hour, open, there, out, (double)far, f ? f->radius : 0u, n, mi.chest, sold);
            sells |= open && there && !n, elsewhere |= out || !open, may |= open && !out;
        }
        if (sells && !sold) problem("talk", a.ref_id, at, "%s is a merchant at his place and hour (%.1f) and no line opens the shop; he says \"%s\"", name.c_str(), (double)hour, greets.c_str());
        if (sold && elsewhere && !may) problem("talk", a.ref_id, at, "%s sells out of his hours or away from his shop (%.1f)", name.c_str(), (double)hour);
    }
    std::printf("  talk: %d people, %d without a talk\n", met, mute);
}

// ---------------------------------------------------------------- use
struct Look { u32 anims = 0, gen = 0, doors = 0; u64 script = 0, hash = 0; bool menu = false; std::string notices; };
static Look look() { // all that a lever could have changed
    Look l;
    const OskScriptStats s = ig_script_stats();
    l.script = s.instructions;
    l.gen = osk_quest_enable_gen(ig_qs()), l.doors = osk_quest_door_gen(ig_qs());
    l.menu = osk_ui_active() || osk_ui_box_active() || osk_dialogue_active() || ig_frame()->transition != OSK_APP_TRANSITION_NONE;
    l.notices = ig_notices();
    each_ref([&](const OskWorldCell &, u32, const OskCellRef &r) {
        if (!(r.flags & (OSK_REFF_ACTIVATOR | OSK_REFF_DOOR | OSK_REFF_PERSISTENT))) return;
        OskWorldPropState st;
        if (!osk_world_prop_state(r.form_id, &st)) return;
        l.anims += st.animating || st.translating;
        l.hash = l.hash * 31 + (u64)(st.anim ? st.anim[0] + st.anim[std::strlen(st.anim) / 2] * 7 : 0) + st.moved * 3u + (u64)(st.value * 50.f) + (st.animating ? 1000003u : 0u);
    });
    return l;
}
static bool changed(const Look &a, const Look &b) {
    return b.menu || a.gen != b.gen || a.doors != b.doors || a.anims != b.anims || a.hash != b.hash || a.notices != b.notices;
}
// Would the crosshair find it from there? The same ray the game asks with, before anybody is put anywhere (a try costs 30 frames).
static bool in_view(IgV3 feet, IgV3 at, u32 ref, f32 size) {
    const IgV3 eye = {feet.x, feet.y, feet.z + 112.f};
    const f32 l = ig_dist(eye, at);
    if (l < 1.f || l - size > 185.f) return false;
    const f32 o[3] = {eye.x, eye.y, eye.z}, d[3] = {(at.x - eye.x) / l, (at.y - eye.y) / l, (at.z - eye.z) / l};
    OskRayHit h;
    return !osk_collision_raycast(osk_app_collision(), o, d, l, &h) || owner_ref(h.owner) == ref || h.distance > l - std::fmin(size, 60.f) - 6.f;
}
// Points all over a thing where it lies now, and which of them the crosshair would find it at from there: in a heap of
// sacks only a corner shows.
static std::vector<IgV3> points_of(u32 ref, u32 cell, u32 index, const f32 m[12]) {
    std::vector<IgV3> out;
    f32 mn[3], mx[3];
    (void)ref;
    if (!osk_world_ref_bounds(cell, index, mn, mx)) return out;
    for (f32 z : {0.5f, 0.9f, 0.1f})
        for (f32 x : {0.5f, 0.12f, 0.88f, 0.3f, 0.7f})
            for (f32 y : {0.5f, 0.12f, 0.88f, 0.3f, 0.7f}) {
                const f32 p[3] = {mn[0] + x * (mx[0] - mn[0]), mn[1] + y * (mx[1] - mn[1]), mn[2] + z * (mx[2] - mn[2])};
                out.push_back({m[0] * p[0] + m[1] * p[1] + m[2] * p[2] + m[3], m[4] * p[0] + m[5] * p[1] + m[6] * p[2] + m[7], m[8] * p[0] + m[9] * p[1] + m[10] * p[2] + m[11]});
            }
    return out;
}
static bool picked_from(IgV3 feet, IgV3 at, u32 ref) {
    const f32 eye[3] = {feet.x, feet.y, feet.z + 112.f};
    const f32 l = ig_dist({eye[0], eye[1], eye[2]}, at);
    if (l < 1.f || l > 175.f) return false;
    const f32 d[3] = {(at.x - eye[0]) / l, (at.y - eye[1]) / l, (at.z - eye[2]) / l};
    OskRayHit h;
    OskWorldItemTarget t;
    return osk_witems_pick(eye, d, 180.f, osk_collision_raycast(osk_app_collision(), eye, d, 244.f, &h) ? h.distance : 1e9f, &t) && t.ref == ref;
}
static void quiet();
static void put(IgV3 at, f32 heading) { // there, with nobody talking to him (a guard who wants his fine, "Halt!")
    quiet();
    ig_stand(at, heading);
    if (osk_dialogue_active()) quiet();
}
static std::set<u32> s_instead; // what the crosshair offered in its place
static bool approach(u32 ref) { // from where one can stand: the navmesh round it, else any floor
    IgV3 at;
    const OskWorldCell *cell;
    u32 index;
    if (!ig_ref(ref, &at, &cell, &index)) return false;
    const OskCellRef &r = cell->refs[index];
    f32 m[12];
    IgV3 mid = {r.sphere[0], r.sphere[1], r.sphere[2]};
    if (osk_world_ref_matrix(ref, m)) mid.x += m[3] - at.x, mid.y += m[7] - at.y, mid.z += m[11] - at.z, at = {m[3], m[7], m[11]}; // (it was moved)
    if (app_phys_pose(ref, m)) mid.x += m[3] - at.x, mid.y += m[7] - at.y, mid.z += m[11] - at.z, at = {m[3], m[7], m[11]}; // (or fell)
    const f32 size = r.sphere[3] > 0.f ? r.sphere[3] : 40.f; // (a volume: no model, so no sphere)
    const std::vector<IgV3> all = osk_witems_ref_candidate(&r) || r.flags & OSK_REFF_CONTAINER ? points_of(ref, cell->id, index, m) : std::vector<IgV3>();
    if (getenv("OSK_SWEEP_TRACE") && !all.empty()) {
        f32 w[12], mn[3], mx[3];
        osk_world_ref_bounds(cell->id, index, mn, mx);
        std::printf("  %08X: fell %d, at %.0f %.0f %.0f, middle %.0f %.0f %.0f, bounds %.1f %.1f %.1f to %.1f %.1f %.1f, enabled %d taken %d\n", ref, app_phys_pose(ref, w), (double)at.x, (double)at.y, (double)at.z, (double)all[0].x, (double)all[0].y, (double)all[0].z,
                    (double)mn[0], (double)mn[1], (double)mn[2], (double)mx[0], (double)mx[1], (double)mx[2], osk_world_ref_enabled(cell->id, index), osk_witems_is_taken(ref));
    }
    int found = 0;
    for (f32 d : {90.f, 60.f, 120.f, 150.f, 35.f})
        for (int k = 0; k < 16 && found < 6 && !all.empty(); k++) {
            const f32 h = (f32)k * (f32)M_PI / 8.f;
            IgV3 from = {mid.x - std::sin(h) * d, mid.y - std::cos(h) * d, at.z};
            const s32 t = tri_at(from, 24.f);
            if (t < 0 || std::fabs(s_tri[(size_t)t].mid.z - at.z) > 250.f) continue;
            from.z = floor_under({from.x, from.y, s_tri[(size_t)t].mid.z}, 60.f, 200.f);
            if (from.z < -1e8f) continue;
            for (const IgV3 &a : all) {
                if (!picked_from(from, a, ref)) continue;
                found++;
                put({from.x, from.y, from.z + 4.f}, h);
                if (const u32 got = ig_aim(a, 30); got == ref) return true;
                else if (got) s_instead.insert(got);
                break;
            }
        }
    int tries = 0;
    for (int mesh = 1; mesh >= 0; mesh--)
        for (f32 d : {90.f, 130.f, 60.f, 165.f})
            for (int k = 0; k < 12 && tries < 14; k++) {
                const f32 h = (f32)k * (f32)M_PI / 6.f;
                IgV3 from = {mid.x - std::sin(h) * d, mid.y - std::cos(h) * d, at.z};
                if (mesh) {
                    const s32 t = tri_at(from, 24.f);
                    if (t < 0 || std::fabs(s_tri[(size_t)t].mid.z - at.z) > 250.f) continue;
                    from.z = s_tri[(size_t)t].mid.z;
                }
                from.z = floor_under(from, 60.f, 200.f);
                if (from.z < -1e8f) continue;
                for (const IgV3 &a : {mid, IgV3{at.x, at.y, at.z + 40.f}, IgV3{at.x, at.y, at.z + 5.f}, IgV3{mid.x, mid.y, mid.z + 0.4f * size}}) {
                    if (!in_view(from, a, ref, size)) continue;
                    tries++;
                    put({from.x, from.y, from.z + 4.f}, h);
                    const u32 got = ig_aim(a, 20);
                    if (got == ref) return true;
                    if (got) s_instead.insert(got);
                    if (getenv("OSK_SWEEP_TRACE")) {
                        const IgV3 p = ig_player(), eye = {from.x, from.y, from.z + 112.f};
                        const f32 l = ig_dist(eye, a), o[3] = {eye.x, eye.y, eye.z}, dir[3] = {(a.x - eye.x) / l, (a.y - eye.y) / l, (a.z - eye.z) / l};
                        OskRayHit hit{};
                        const bool hits = osk_collision_raycast(osk_app_collision(), o, dir, l, &hit);
                        std::printf("  %08X from %.0f %.0f %.0f (is at %.0f %.0f %.0f), %.0f away, size %.0f: offered %08X \"%s\", the ray hits %08X at %.0f\n", ref, (double)from.x, (double)from.y, (double)from.z,
                                    (double)p.x, (double)p.y, (double)p.z, (double)l, (double)size, got, ig_prompt().c_str(), hits ? owner_ref(hit.owner) : 0u, hits ? (double)hit.distance : 0.);
                    }
                }
            }
    if (getenv("OSK_SWEEP_TRACE")) std::printf("  %08X: the pick finds it at %d of %zu points,\n", ref, found, all.size());
    if (getenv("OSK_SWEEP_TRACE")) std::printf("  %08X: nothing after %d tries, at %.0f %.0f %.0f, middle %.0f %.0f %.0f, size %.0f\n", ref, tries, (double)at.x, (double)at.y, (double)at.z, (double)mid.x, (double)mid.y, (double)mid.z, (double)size);
    return false;
}
static void unlock(u32 ref) {
    char line[40];
    std::snprintf(line, sizeof line, "prid %08x", ref);
    ig_console(line);
    ig_console("unlock");
    ig_console("prid");
}
// What has no shape but in the editor is offered to nobody: the marker a miner stands at ("This should not be visible"), what
// links two traps. Seats and those who only speak are meant to be found there.
static void check_hidden() {
    int n = 0;
    each_ref([&](const OskWorldCell &, u32, const OskCellRef &r) {
        if (!(r.flags & OSK_REFF_MARKER) || !osk_quest_usable(ig_qs(), r.form_id) || osk_quest_ref_kind(ig_qs(), r.form_id) == OSK_FOURCC('T', 'A', 'C', 'T')) return;
        const char *what = osk_quest_ref_name(ig_qs(), r.form_id);
        if (std::strstr(what, "Rack") || std::strstr(what, "Plaque") || std::strstr(what, "Slot") || std::strstr(what, "Snowbank")) return; // (a volume drawn over what one sees)
        n++;
        problem("hidden", r.form_id, {r.pos[0], r.pos[1], r.pos[2]}, "can be used (\"%s\")", osk_quest_ref_name(ig_qs(), r.form_id));
    });
    std::printf("  hidden: %d\n", n);
}
static void check_use() {
    struct Use { u32 ref; IgV3 at; u32 flags; };
    std::vector<Use> all;
    each_ref([&](const OskWorldCell &, u32, const OskCellRef &r) {
        if (r.flags & OSK_REFF_MARKER || !(r.flags & (OSK_REFF_ACTIVATOR | OSK_REFF_DOOR))) return;
        if (osk_quest_parent_only(ig_qs(), r.form_id)) return;
        all.push_back({r.form_id, {r.pos[0], r.pos[1], r.pos[2]}, r.flags});
    });
    std::set<u32> load;
    for (const auto &d : load_doors()) load.insert(d.first);
    int tried = 0;
    for (const Use &u : all) {
        if (load.count(u.ref) || tried >= 60) continue; // (check_doors goes through those)
        if (!here() && !back_in()) return;
        const bool door = (u.flags & OSK_REFF_DOOR) != 0;
        const char *name = osk_quest_ref_name(ig_qs(), u.ref);
        if (door && (!name || !name[0])) continue; // (the hinge of a tripwire: worked by its trap)
        if (!door && !osk_quest_usable(ig_qs(), u.ref)) continue; // no name, no script: scenery (and see `near-full` below)
        tried++;
        unlock(u.ref);
        ig_notices_clear();
        if (!approach(u.ref)) {
            IgV3 o;
            if (ig_offered() && ig_ref(ig_offered(), &o) && ig_dist(o, u.at) < 8.f) continue; // (a claw door's rings, one within the other)
            problem("use", u.ref, u.at, "the crosshair never offers it (\"%s\")", osk_quest_ref_name(ig_qs(), u.ref));
            continue;
        }
        const std::string prompt = ig_prompt();
        ig_notices_clear();
        const Look a = look();
        ig_press(OSK_BTN_CROSS, 0);
        bool any = false;
        u64 ran = 0;
        for (int i = 0; i < (ran > 40 ? 300 : 75) && !any; i++) { // (a script that is at it: an ore vein takes several blows)
            ig_idle(1);
            const Look b = look();
            any = changed(a, b), ran = b.script - a.script;
        }
        if (!any) problem("use", u.ref, u.at, "CROSS does nothing one could see in 2.5 s (\"%s\"; %llu script instructions)", prompt.c_str(), (unsigned long long)ran);
        ig_idle(20);
        quiet();
    }
    std::printf("  use: %d of %zu\n", tried, all.size());
}

// ---------------------------------------------------------------- take
static void check_take() {
    int boxes = 0, items = 0, books = 0;
    std::vector<std::pair<u32, IgV3>> cont;
    each_ref([&](const OskWorldCell &, u32, const OskCellRef &r) {
        if (r.flags & OSK_REFF_CONTAINER && !(r.flags & OSK_REFF_MARKER) && !osk_quest_parent_only(ig_qs(), r.form_id)) cont.push_back({r.form_id, {r.pos[0], r.pos[1], r.pos[2]}});
    });
    for (const auto &c : cont) {
        if (boxes >= 40 || (!here() && !back_in())) break;
        boxes++;
        unlock(c.first);
        if (!approach(c.first)) {
            IgV3 o;
            if (!ig_ref(c.first, &o)) continue;
            const f32 z = floor_under(o, 60.f, 160.f);
            const s32 t = tri_at(o, 200.f);
            if (z < -1e8f || t < 0 || std::fabs(s_tri[(size_t)t].mid.z - o.z) > 160.f) continue; // (a merchant's chest, kept under the floor)
            problem("take", c.first, c.second, "the crosshair never offers this container");
            continue;
        }
        ig_press(OSK_BTN_CROSS, 0);
        if (!ig_until(40, [] { return osk_ui_screen() == OSK_UI_CONTAINER; })) problem("take", c.first, c.second, "CROSS does not open this container (\"%s\", %s)", ig_prompt().c_str(), ig_notices().c_str());
        quiet();
    }
    for (const Thing &t : P->things) {
        IgV3 at;
        const OskWorldCell *cell;
        u32 i;
        if (t.kind != "item" || !ig_ref(t.ref, &at, &cell, &i) || !osk_world_ref_enabled(cell->id, i)) continue;
        if (!osk_item_shown(cell->refs[i].base_form_id)) continue; // (without a name, as the plain knife and fork: not for the player)
        if (!here() && !back_in()) break;
        items++;
        s_instead.clear();
        bool near = approach(t.ref);
        for (int round = 0; round < 12 && !near; round++) { // what lies on it or before it is taken first, as anybody would
            bool any = false;
            for (const u32 o : std::set<u32>(s_instead)) {
                const OskWorldCell *oc;
                IgV3 op;
                u32 oi;
                if (ig_ref(o, &op, &oc, &oi) && osk_items_kind(oc->refs[oi].base_form_id) != OSK_ITEM_NONE && !osk_witems_is_taken(o)) osk_witems_set_taken(o, 1), any = true;
            }
            s_instead.clear();
            if (!any) break;
            ig_idle(20);
            near = approach(t.ref);
        }
        if (!near) {
            std::string o;
            for (const u32 r : s_instead) { char b[16]; std::snprintf(b, sizeof b, " %08X", r); if (o.size() < 60) o += b; }
            problem("take", t.ref, at, "the crosshair never offers this thing%s%s", o.empty() ? "" : ", but", o.c_str());
            continue;
        }
        const bool tome = ig_prompt().find("Spell Tome") != std::string::npos; // (taken, never read where it lies)
        const u32 base = cell->refs[i].base_form_id;
        const s32 had = osk_inv_count(osk_inv_player(), base);
        const auto gone = [&] { return !osk_world_ref_enabled(cell->id, i); };
        ig_press(OSK_BTN_CROSS, 0);
        if (!ig_until(40, [&] { return gone() || osk_ui_active(); })) problem("take", t.ref, at, "CROSS does not take it (\"%s\", %s)", ig_prompt().c_str(), ig_notices().c_str());
        else if (osk_ui_screen() == OSK_UI_BOOK) { // read, and taken out of the menu
            books++;
            if (tome) problem("take", t.ref, at, "a spell tome is opened");
            ig_idle(20), ig_press(OSK_BTN_CROSS, 0);
            if (!ig_until(40, [&] { return gone() && !osk_ui_active(); }) || osk_inv_count(osk_inv_player(), base) <= had) problem("take", t.ref, at, "CROSS does not take the open book (gone %d, menu %d, has %d of %d)", (int)gone(), (int)osk_ui_active(), (int)osk_inv_count(osk_inv_player(), base), (int)had);
        } else if (tome && osk_inv_count(osk_inv_player(), base) <= had) problem("take", t.ref, at, "a spell tome, not taken");
        quiet();
    }
    std::printf("  take: %d containers of %zu, %d things, %d books read\n", boxes, cont.size(), items, books);
}

// ---------------------------------------------------------------- trap
static void check_traps() {
    int plates = 0, webs = 0;
    for (const Thing &t : P->things) {
        IgV3 at;
        const OskWorldCell *cell;
        u32 i;
        if ((t.kind != "plate" && t.kind != "web") || !ig_ref(t.ref, &at, &cell, &i) || !osk_world_ref_enabled(cell->id, i)) continue;
        if (!here() && !back_in()) break;
        const f32 *s = cell->refs[i].sphere;
        if (t.kind == "plate") {
            plates++;
            const f32 z = floor_under({at.x, at.y, at.z}, 60.f, 200.f);
            ig_stand({at.x + 170.f, at.y, z + 8.f}, 0.f);
            ig_idle(15);
            const Look a = look();
            bool any = false;
            ig_stand({at.x, at.y, (z > -1e8f ? z : at.z) + 8.f}, 0.f);
            for (int k = 0; k < 60 && !any; k++) ig_idle(1), any = changed(a, look());
            if (!any && getenv("OSK_SWEEP_TRACE")) {
                OskWorldPropState st{};
                osk_world_prop_state(t.ref, &st);
                std::printf("  %08X: he stands at %.0f %.0f %.0f, the floor %.0f, it %.0f %.0f %.0f; script %llu, now \"%s\" (animating %d), %u in it\n", t.ref, (double)ig_player().x, (double)ig_player().y, (double)ig_player().z, (double)z,
                            (double)at.x, (double)at.y, (double)at.z, (unsigned long long)(look().script - a.script), st.anim ? st.anim : "", st.animating, 0u);
            }
            if (!any) problem("trap", t.ref, at, "stepping on it sets nothing off");
        } else {
            webs++;
            ig_arm(IG_SWORD);
            const bool was = osk_world_ref_enabled(cell->id, i) != 0;
            const Look a = look();
            bool any = false;
            for (int k = 0; k < 8 && !any; k++) {
                const f32 h = (f32)k * (f32)M_PI / 4.f;
                const f32 z = floor_under({s[0] - std::sin(h) * 80.f, s[1] - std::cos(h) * 80.f, at.z}, 80.f, 250.f);
                if (z < -1e8f) continue;
                ig_stand({s[0] - std::sin(h) * 80.f, s[1] - std::cos(h) * 80.f, z + 6.f}, h);
                ig_aim({s[0], s[1], s[2]}, 15);
                for (int b = 0; b < 3 && !any; b++) ig_press(OSK_BTN_R, 24), any = changed(a, look()) || was != (osk_world_ref_enabled(cell->id, i) != 0) || osk_world_ref_mesh(t.ref, nullptr, nullptr);
            }
            if (!any) problem("trap", t.ref, at, "a sword does not break it");
            ig_lower();
        }
        quiet();
    }
    std::printf("  trap: %d plates, %d that break\n", plates, webs);
}

// ---------------------------------------------------------------- walk
static f32 wrap(f32 a) { while (a > (f32)M_PI) a -= 2.f * (f32)M_PI; while (a < -(f32)M_PI) a += 2.f * (f32)M_PI; return a; }
static void steer(IgV3 to, f32 side, bool jump) { // one frame with the stick
    const IgV3 p = ig_player();
    const f32 *v = ig_frame()->view.view;
    const f32 ey = wrap(std::atan2(to.x - p.x, to.y - p.y) - std::atan2(-v[8], -v[9]));
    OskInput in{};
    in.rx = std::fmax(-1.f, std::fmin(1.f, ey * 6.f));
    in.ry = std::fmax(-1.f, std::fmin(1.f, -std::asin(std::fmax(-1.f, std::fmin(1.f, -v[10]))) * 6.f));
    in.ly = std::fabs(ey) < 0.7f ? 1.f : 0.f;
    in.lx = side;
    if (jump) in.buttons = in.pressed = OSK_BTN_TRIANGLE;
    ig_step(in);
}
static std::set<u32> s_tried; // openers and doors used in this place, once each
static bool open_way(IgV3 to) { // what stands before him: a door is opened, a gate by what works it. true = something was done
    f32 d;
    const IgV3 p = ig_player();
    const u32 ref = blocker(p, to, &d);
    if (ref > 1) {
        IgV3 at;
        const OskWorldCell *cell;
        u32 i;
        if (!ig_ref(ref, &at, &cell, &i)) return false;
        const OskCellRef &r = cell->refs[i];
        f32 op[3];
        const u32 by = osk_quest_opener_of(ig_qs(), ref, 0, r.pos, 20000.f, op);
        if (by && s_tried.insert(by).second) {
            const IgV3 was = p;
            if (approach(by)) ig_press(OSK_BTN_CROSS, 0);
            else osk_quest_activate(ig_qs(), by, IG_PLAYER);
            ig_idle(240);
            quiet();
            if (here()) ig_stand(was, 0.f);
            return true;
        }
        if (r.flags & (OSK_REFF_DOOR | OSK_REFF_ACTIVATOR) && s_tried.insert(ref).second) {
            unlock(ref);
            ig_aim({r.sphere[0], r.sphere[1], p.z + 70.f}, 20);
            if (ig_offered() != ref) ig_aim({to.x, to.y, p.z + 80.f}, 15);
            if (ig_offered() != ref) ig_aim({at.x, at.y, p.z + 70.f}, 15);
            if (ig_offered() != ref && approach(ref)) { // (too near to it to look at it)
                ig_press(OSK_BTN_CROSS, 0);
                ig_idle(75);
                quiet();
                if (here()) ig_stand(p, 0.f);
                return true;
            }
            ig_press(OSK_BTN_CROSS, 0);
            ig_idle(75);
            if (getenv("OSK_SWEEP_TRACE")) {
                OskWorldPropState st{};
                const IgV3 q = ig_player();
                osk_world_prop_state(ref, &st);
                std::printf("  opens %08X from %.0f %.0f %.0f, offered %08X \"%s\", said %s; now %s value %.2f moving %d, menu %d talk %d\n", ref, (double)q.x, (double)q.y, (double)q.z, ig_offered(), ig_prompt().c_str(), ig_notices().c_str(), st.anim ? st.anim : "-", (double)st.value, st.animating, (int)osk_ui_active(), (int)osk_dialogue_active());
            }
            quiet();
            return true;
        }
    }
    return false;
}
static bool walk_way(const std::vector<IgV3> &w, u32 goal, std::vector<IgV3> &stuck_at, int *budget) {
    size_t next = 0;
    int still = 0, tries = 0;
    f32 best = 1e9f;
    while (next < w.size() && *budget > 0) {
        if (!here()) return false; // (a door of its own accord)
        const IgV3 p = ig_player(), to = w[next];
        const f32 d = std::hypot(to.x - p.x, to.y - p.y);
        if (d < 34.f && std::fabs(to.z - p.z) < 160.f) { next++, still = 0, best = 1e9f, tries = 0; continue; }
        if (d < best - 4.f) best = d, still = 0;
        else still++;
        const bool fell = p.z < to.z - 400.f;
        if (still > 40 || fell) {
            if (!fell && tries < 6) {
                tries++, still = 0, best = 1e9f;
                if (tries == 1 && open_way(to)) continue;
                if (tries == 2) for (int k = 0; k < 14; k++) steer(to, 1.f, false);
                if (tries == 3) for (int k = 0; k < 14; k++) steer(to, -1.f, false);
                if (tries == 4) for (int k = 0; k < 20; k++) steer(to, 0.f, k == 0);
                if (tries == 5 && open_way(to)) continue;
                continue;
            }
            bool known = false;
            for (const IgV3 &s : stuck_at) known = known || ig_dist(s, p) < 160.f;
            if (!known) {
                f32 far_;
                const u32 by = blocker(p, to, &far_);
                stuck_at.push_back(p);
                if (getenv("OSK_SWEEP_TRACE")) // what is there on the way, height by height
                    for (f32 up = 4.f; up < 130.f; up += 12.f) {
                        const f32 l = std::hypot(to.x - p.x, to.y - p.y), o[3] = {p.x, p.y, p.z + up}, dir[3] = {(to.x - p.x) / l, (to.y - p.y) / l, 0.f};
                        OskRayHit hit;
                        if (osk_collision_raycast(osk_app_collision(), o, dir, 90.f, &hit)) std::printf("  +%.0f: %.0f to %08X normal %.2f %.2f %.2f\n", (double)up, (double)hit.distance, owner_ref(hit.owner), (double)hit.normal[0], (double)hit.normal[1], (double)hit.normal[2]);
                    }
                if (fell) problem("walk", 0, to, "on the way to %08X he falls from here to %.0f %.0f %.0f", goal, (double)p.x, (double)p.y, (double)p.z);
                else problem("walk", by > 1 ? by : 0, p, "stuck on the way to %08X, next %.0f %.0f %.0f; before him: %s", goal, (double)to.x, (double)to.y, (double)to.z,
                             by > 1 ? "the thing named here" : by ? "the ground" : "nothing solid");
            }
            size_t on = next; // a bit further, put down there
            while (on + 1 < w.size() && ig_dist(w[on], to) < 200.f) on++;
            const f32 z = floor_under(w[on], 60.f, 160.f);
            ig_stand({w[on].x, w[on].y, (z > -1e8f ? z : w[on].z) + 8.f}, 0.f);
            next = on + 1, still = 0, best = 1e9f, tries = 0;
            continue;
        }
        steer(to, 0.f, false);
        (*budget)--;
        if (osk_ui_active() || osk_ui_box_active() || osk_dialogue_active()) quiet();
    }
    return next >= w.size();
}
static void check_walk() {
    if (s_tri.empty()) return;
    s_tried.clear();
    if (!back_in()) return;
    std::vector<std::pair<u32, IgV3>> goals;
    for (const auto &d : load_doors()) goals.push_back(d);
    s32 at = tri_at(P->at, 200.f);
    if (at < 0) { problem("walk", 0, P->at, "no navmesh where one comes in"); return; }
    { // and the ends of it: the triangles farthest from all that was chosen before
        const s32 isle = s_tri[(size_t)at].island;
        std::vector<IgV3> have(1, s_tri[(size_t)at].mid);
        for (const auto &g : goals) have.push_back(g.second);
        for (int k = 0; k < (P->inside ? 10 : 6); k++) {
            f32 bd = 500.f;
            IgV3 b{};
            for (const Tri &t : s_tri) {
                if (t.island != isle || t.flags & OSK_NAVT_WATER || area(t) < 1500.f) continue;
                if (!P->inside && (std::fabs(t.mid.x - P->at.x) > 3000.f || std::fabs(t.mid.y - P->at.y) > 3000.f)) continue;
                f32 m = 1e9f;
                for (const IgV3 &h : have) m = std::fmin(m, ig_dist(h, t.mid));
                if (m > bd) bd = m, b = t.mid;
            }
            if (bd <= 500.f) break;
            have.push_back(b), goals.push_back({0, b});
        }
    }
    int budget = 15000, done = 0;
    const size_t total = goals.size();
    std::vector<IgV3> stuck;
    while (!goals.empty() && budget > 0) {
        const s32 from = tri_at(ig_player(), 200.f);
        size_t best = 0;
        f32 bd = 1e18f;
        for (size_t i = 0; i < goals.size(); i++) {
            const f32 d = ig_dist(ig_player(), goals[i].second);
            if (d < bd) bd = d, best = i;
        }
        const auto g = goals[best];
        goals.erase(goals.begin() + (long)best);
        const auto k = s_door_tri.find(g.first);
        const std::vector<IgV3> w = way(from, k != s_door_tri.end() ? k->second : tri_at(g.second, 200.f));
        if (w.empty()) continue; // (check_islands says so)
        done += walk_way(w, g.first, stuck, &budget);
        if (!here() && !back_in()) return;
    }
    std::printf("  walk: %d of %zu ways, %d frames left\n", done, total, budget);
}

// ---------------------------------------------------------------- door
static void check_doors() {
    for (const auto &d : load_doors()) {
        if (!back_in()) return;
        IgV3 pos;
        const OskWorldCell *cell;
        u32 i;
        if (!ig_ref(d.first, &pos, &cell, &i)) continue;
        const OskDoorLink *l = osk_world_door_for_ref(cell->id, i);
        if (!l || osk_quest_parent_only(ig_qs(), d.first) || !osk_world_ref_enabled(cell->id, i)) continue; // (Solitude's gate has a twin, one of them is off)
        const u32 base = cell->refs[i].base_form_id;
        if (base == 0x31897 || base == 0x180D8 || base == 0x351EB) continue; // (one walks into those: check_auto)
        if (l->flags & OSK_DOORLINK_DEST_UNRESOLVED) { problem("door", d.first, pos, "it leads nowhere (its other side %08X is not in the data)", l->dest_door_form_id); continue; }
        const OskDoorLink want = *l;
        unlock(d.first);
        ig_notices_clear();
        const u32 done = ig_frame()->transitions_done;
        for (int k = 0; k < 2; k++) { // before it first: some open by themselves
            const f32 h = std::atan2(pos.x - d.second.x, pos.y - d.second.y);
            ig_stand({d.second.x, d.second.y, d.second.z + 6.f}, h);
            if (ig_frame()->transition != OSK_APP_TRANSITION_NONE || ig_aim({cell->refs[i].sphere[0], cell->refs[i].sphere[1], cell->refs[i].sphere[2]}, 25) == d.first) break;
            if (ig_aim({pos.x, pos.y, pos.z + 60.f}, 25) == d.first) break;
        }
        if (ig_frame()->transition == OSK_APP_TRANSITION_NONE && ig_frame()->transitions_done == done) {
            const auto goes = [&] { return ig_frame()->transition != OSK_APP_TRANSITION_NONE || ig_frame()->transitions_done != done; };
            bool open = false, offered = false;
            for (int k = 0; k < 9 && !open && ig_offered() != d.first; k++) { // one that opens by itself: walks into it, from all sides
                if ((open = goes())) break;
                const f32 h = (f32)k * (f32)M_PI / 4.f, r = k < 8 ? 140.f : 0.f;
                IgV3 at = {pos.x + std::sin(h) * r, pos.y + std::cos(h) * r, pos.z};
                at.z = floor_under(at, 120.f, 400.f);
                if (at.z < -1e8f) continue;
                ig_stand({at.x, at.y, at.z + 6.f}, h + (f32)M_PI);
                for (int f = 0; f < 12 && !(open = goes()); f++) ig_walk_to(pos, 20.f, 5);
            }
            for (int k = 0; k < 3 && !open; k++) { // (a scene's word or a message in between is no fault of the door)
                quiet();
                if (k) ig_idle(60);
                if ((open = goes())) break;
                if (ig_offered() != d.first && !approach(d.first)) { open = goes(); continue; }
                offered = true;
                if (getenv("OSK_SWEEP_TRACE")) std::printf("  door %08X try %d from %.0f %.0f %.0f: \"%s\", offered %08X door %08X\n", d.first, k, (double)ig_player().x, (double)ig_player().y, (double)ig_player().z, ig_prompt().c_str(), ig_offered(), ig_frame()->door_target);
                ig_press(OSK_BTN_CROSS, 0);
                open = ig_until(60, goes);
            }
            if (!open) {
                if (offered) problem("door", d.first, pos, "CROSS does not open it (\"%s\", %s, menu %d, talk %d)", ig_prompt().c_str(), ig_notices().c_str(), (int)osk_ui_active(), (int)osk_dialogue_active());
                else problem("door", d.first, pos, "the crosshair never offers this load door and walking into it does nothing");
                quiet();
                continue;
            }
        }
        if (!ig_settle(done)) { problem("door", d.first, pos, "the way through never ends"); return; }
        ig_idle(12);
        const u32 there = want.dest_world_form_id ? want.dest_world_form_id : want.dest_cell_form_id;
        if (ig_frame()->location_form != there) { problem("door", d.first, pos, "it leads to %08X, should be %08X", ig_frame()->location_form, there); continue; }
        ig_idle(30);
        const IgV3 p = ig_player(), to = {want.dest_pos[0], want.dest_pos[1], want.dest_pos[2]};
        if (std::hypot(p.x - to.x, p.y - to.y) > 60.f || std::fabs(p.z - to.z) > 100.f) {
            if (getenv("OSK_SWEEP_TRACE"))
                for (int k = 0; k < 17; k++) {
                    const f32 h = (f32)k * (f32)M_PI / 4.f, rr = k < 8 ? 40.f : k < 16 ? 90.f : 0.f;
                    const IgV3 q = {to.x + std::sin(h) * rr, to.y + std::cos(h) * rr, to.z};
                    std::printf("  out %08X %+.0f %+.0f: floor at %.0f\n", d.first, (double)(q.x - to.x), (double)(q.y - to.y), (double)floor_under(q, 100.f, 400.f));
                }
            problem("door", d.first, pos, "he should come out at %.0f %.0f %.0f of %08X, is at %.0f %.0f %.0f", (double)to.x, (double)to.y, (double)to.z, there, (double)p.x, (double)p.y, (double)p.z);
        } else { // and can he walk off?
            f32 most = 0.f;
            for (int k = 0; k < 24 && most < 60.f; k++) {
                if (!(k % 8)) quiet(), ig_idle(k ? 90 : 1);
                ig_stand(p, 0.f);
                const f32 h = (f32)k * (f32)M_PI / 4.f;
                ig_walk_to({p.x + std::sin(h) * 200.f, p.y + std::cos(h) * 200.f, p.z}, 40.f, 45);
                if (ig_frame()->transition != OSK_APP_TRANSITION_NONE) break;
                most = std::fmax(most, std::hypot(ig_player().x - p.x, ig_player().y - p.y));
                if (getenv("OSK_SWEEP_TRACE")) std::printf("  away %d: at %.0f %.0f %.0f\n", k, (double)ig_player().x, (double)ig_player().y, (double)ig_player().z);
            }
            if (most < 60.f && ig_frame()->transition == OSK_APP_TRANSITION_NONE) problem("door", d.first, pos, "behind it, at %.0f %.0f %.0f of %08X, he cannot walk away (%.0f units at most, menu %d, talk %d)", (double)p.x, (double)p.y, (double)p.z, there, (double)most, (int)osk_ui_active(), (int)osk_dialogue_active());
        }
        if (ig_frame()->transition != OSK_APP_TRANSITION_NONE) ig_settle(ig_frame()->transitions_done);
    }
}

// An automatic door (a cave's mouth): who has come out of it stands there in peace, and it takes him when he walks at it.
static void check_auto() {
    for (const auto &d : load_doors()) {
        if (!back_in()) return;
        IgV3 pos;
        const OskWorldCell *cell;
        u32 i;
        if (!ig_ref(d.first, &pos, &cell, &i)) continue;
        const u32 base = cell->refs[i].base_form_id;
        if (!osk_app_door_automatic(base) || osk_quest_parent_only(ig_qs(), d.first)) continue;
        const u32 done = ig_frame()->transitions_done;
        const auto goes = [&] { return ig_frame()->transition != OSK_APP_TRANSITION_NONE || ig_frame()->transitions_done != done; };
        const f32 at[3] = {d.second.x, d.second.y, d.second.z};
        quiet();
        osk_app_arrival_hold(at);
        ig_stand({at[0], at[1], at[2] + 6.f}, std::atan2(pos.x - at[0], pos.y - at[1]));
        ig_until(60, goes);
        bool open = goes();
        std::printf("AUTO %08X tried\n", d.first);
        if (open) problem("auto", d.first, pos, "it takes one back who has just come out of it at %.0f %.0f %.0f", (double)at[0], (double)at[1], (double)at[2]);
        f32 near = 1e9f;
        if (!open && std::hypot(std::hypot(at[0] - pos.x, at[1] - pos.y), at[2] - pos.z) < 350.f) continue; // (let out inside its ring: he has to have been away from it first)
        IgV3 last = ig_player();
        for (int f = 0, round = 0; f < 90 && !open; f++) {
            // held by a rock in the straight way: round it, farther each time, on one side and then the other
            const f32 way = std::atan2(pos.x - ig_player().x, pos.y - ig_player().y) + (round & 1 ? 1.f : -1.f) * (round > 4 ? 2.f : 1.2f), far = 40.f + 40.f * (f32)round;
            if (round) ig_walk_to({ig_player().x + std::sin(way) * far, ig_player().y + std::cos(way) * far, ig_player().z}, 10.f, 6 + 4 * round);
            ig_walk_to(pos, 20.f, 5);
            if (std::hypot(ig_player().x - last.x, ig_player().y - last.y) < 6.f * (f32)(round + 1)) round = round < 8 ? round + 1 : 1;
            else if (!round) last = ig_player();
            if ((open = goes())) break;
            near = std::fmin(near, std::hypot(std::hypot(ig_player().x - pos.x, ig_player().y - pos.y), ig_player().z - pos.z));
            if (std::hypot(ig_player().x - pos.x, ig_player().y - pos.y) < 20.f && ig_until(30, goes)) { open = true; break; }
        }
        if (!open && getenv("OSK_SWEEP_TRACE")) // what is right round him
            for (f32 up : {6.f, 30.f, 60.f, 100.f, 125.f})
                for (int k = 0; k < 8; k++) {
                    const IgV3 p = ig_player();
                    const f32 h = (f32)k * (f32)M_PI / 4.f, o[3] = {p.x, p.y, p.z + up}, dir[3] = {std::sin(h), std::cos(h), 0.f};
                    OskRayHit hit;
                    if (osk_collision_raycast(osk_app_collision(), o, dir, 60.f, &hit)) std::printf("  at %.0f %.0f %.0f: +%.0f to %d degrees: %.0f to %08X terrain %d normal %.2f %.2f %.2f\n", (double)p.x, (double)p.y, (double)p.z, (double)up, k * 45, (double)hit.distance, owner_ref(hit.owner), hit.terrain, (double)hit.normal[0], (double)hit.normal[1], (double)hit.normal[2]);
                }
        if (!open) problem("auto", d.first, pos, "walking straight at it does nothing, he came as near as %.0f (moved %.0f, dead %d, menu %d, talk %d, health %.0f)", (double)near, (double)std::hypot(ig_player().x - at[0], ig_player().y - at[1]), osk_app_player_dead(), (int)osk_ui_active(), (int)osk_dialogue_active(), (double)ig_health(0x14));
        if (!goes()) continue;
        ig_settle(done);
        const u32 there = ig_frame()->location_form, n = ig_frame()->transitions_done;
        ig_idle(90); // (nor does the one on the other side send him back)
        if (ig_frame()->transition != OSK_APP_TRANSITION_NONE || ig_frame()->transitions_done != n) {
            ig_settle(n);
            problem("auto", d.first, pos, "through it he came to %08X and was sent on to %08X at once", there, ig_frame()->location_form);
        }
        std::printf("AUTO %08X THROUGH to %08X\n", d.first, there);
    }
}

// Where one arrives he can walk away.
static void check_step() {
    if (!back_in()) return;
    f32 most = 0.f;
    const IgV3 p = ig_player();
    for (int k = 0; k < 16 && most < 60.f; k++) {
        if (k == 8) quiet(), ig_idle(90);
        ig_stand({p.x, p.y, p.z + 4.f}, 0.f);
        const f32 h = (f32)k * (f32)M_PI / 4.f;
        ig_walk_to({p.x + std::sin(h) * 200.f, p.y + std::cos(h) * 200.f, p.z}, 40.f, 45);
        if (ig_frame()->transition != OSK_APP_TRANSITION_NONE) { ig_settle(ig_frame()->transitions_done); return; }
        most = std::fmax(most, std::hypot(ig_player().x - p.x, ig_player().y - p.y));
    }
    std::printf("  step: %.0f units from %.0f %.0f %.0f\n", (double)most, (double)p.x, (double)p.y, (double)p.z);
    if (most < 60.f && getenv("OSK_SWEEP_TRACE")) {
        f32 tz = 0.f;
        const int land = osk_collision_terrain_height(osk_app_collision(), p.x, p.y, &tz, nullptr);
        std::printf("  land %d at %.0f, held for land %d, no land drawn %d, floor below %.0f, above %.0f\n", land, (double)tz, osk_collision_is_blocked_unloaded(osk_app_collision(), p.x, p.y), osk_collision_terrain_hole(osk_app_collision(), p.x, p.y), (double)floor_under(p, 0.f, 20000.f), (double)floor_under({p.x, p.y, p.z + 20000.f}, 0.f, 40000.f));
    }
    if (most < 60.f && getenv("OSK_SWEEP_TRACE")) // what is right round him
        for (f32 up : {6.f, 30.f, 60.f, 100.f, 125.f})
            for (int k = 0; k < 10; k++) {
                const f32 h = (f32)k * (f32)M_PI / 4.f, o[3] = {p.x, p.y, p.z + up}, dir[3] = {k < 8 ? std::sin(h) : 0.f, k < 8 ? std::cos(h) : 0.f, k < 8 ? 0.f : k == 8 ? 1.f : -1.f};
                OskRayHit hit;
                if (osk_collision_raycast(osk_app_collision(), o, dir, 90.f, &hit)) std::printf("  +%.0f %s %d: %.0f to %08X terrain %d normal %.2f %.2f %.2f\n", (double)up, k < 8 ? "side" : k == 8 ? "up" : "down", k * 45, (double)hit.distance, owner_ref(hit.owner), hit.terrain, (double)hit.normal[0], (double)hit.normal[1], (double)hit.normal[2]);
            }
    if (most < 60.f) problem("step", 0, p, "he cannot walk away from here (%.0f units at most, menu %d, talk %d)", (double)most, (int)osk_ui_active(), (int)osk_dialogue_active());
}

// ---------------------------------------------------------------- things
// What comes of drinking, eating and wearing: OSK_SWEEP_THINGS=FILE names them ("A form" eaten or drunk, "W form" worn, "B form"
// an ability, a blessing or a disease he gets, "K form" a perk), in any
// one place. THING kind form name tab the values that change and by how much, tab the effects listed, tab what is left when it
// is off again. scripts/things_sweep.py makes the list and compares with the records.
struct Values { f32 av[OSK_AV_NAMED_COUNT]; OskInvEnchBonuses b; };
static Values values() {
    Values v{};
    for (int i = 0; i < OSK_AV_NAMED_COUNT; i++) (void)osk_quest_actor_value(ig_qs(), IG_PLAYER, i, 0, &v.av[i]);
    for (int i = 24; i < 27; i++) v.av[i] = osk_app_player_get_av(i); // (now, not the most)
    osk_inv_total_bonuses(&v.b);
    return v;
}
static std::string differ(const Values &a, const Values &b) {
    std::string t;
    char w[80];
    for (int i = 0; i < OSK_AV_NAMED_COUNT; i++)
        if (std::fabs(a.av[i] - b.av[i]) > 0.009f) std::snprintf(w, sizeof w, "%s%s%+.2f", t.empty() ? "" : " ", osk_av_names[i], (double)(b.av[i] - a.av[i])), t += w;
    const size_t n = (offsetof(OskInvEnchBonuses, waterbreathing) - offsetof(OskInvEnchBonuses, school_cost_pct)) / 4;
    for (size_t i = 0; i < n; i++) {
        const f32 d = b.b.school_cost_pct[i] - a.b.school_cost_pct[i];
        if (std::fabs(d) > 0.009f) std::snprintf(w, sizeof w, "%sB%zu%+.2f", t.empty() ? "" : " ", i, (double)d), t += w;
    }
    if (a.b.waterbreathing != b.b.waterbreathing) t += " Bwater";
    if (a.b.invisibility != b.b.invisibility) t += " Binvisible";
    return t;
}
static void check_things(const char *file) {
    std::ifstream f(file);
    char kind;
    std::string form;
    OskInventory *own = osk_inv_player();
    ig_console("tgm"); // (mortal again)
    for (u32 i = 0; i < own->n; i++) if (own->s[i].flags & OSK_INVF_EQUIPPED) (void)osk_inv_equip(own->s[i].form, 0);
    ig_idle(10);
    while (f >> kind >> form) {
        const u32 id = (u32)std::strtoul(form.c_str(), nullptr, 16);
        OskItemInfo it{};
        osk_items_get(id, &it);
        osk_inv_end_effects();
        for (int av : {24, 25, 26}) osk_quest_actor_value_set(ig_qs(), IG_PLAYER, osk_av_names[av], OSK_QAV_SET, 300.f), osk_quest_actor_value_set(ig_qs(), IG_PLAYER, osk_av_names[av], OSK_QAV_MOD, 1000.f);
        ig_idle(20);
        if (kind == 'A') for (const char *av : {"Health", "Magicka", "Stamina"}) osk_quest_actor_value_set(ig_qs(), IG_PLAYER, av, OSK_QAV_MOD, -150.f);
        ig_idle(20);
        const Values a = values();
        const bool given = kind == 'B' || kind == 'K';
        const auto perk = [&](const char *how) { char l[64]; std::snprintf(l, sizeof l, "player.%s %08x", how, id); return (int)!ig_console(l); };
        if (!given) osk_inv_add(osk_inv_player(), id, 1, 0);
        const int r = kind == 'K' ? perk("addperk") : kind == 'B' ? (osk_quest_add_spell(ig_qs(), IG_PLAYER, id, 1), 0) : kind == 'A' ? (int)osk_inv_use(id) : (int)osk_inv_equip(id, 1);
        ig_idle(20);
        const Values b = values();
        OskInvEffect e[32];
        const u32 n = osk_inv_effect_list(e, 32);
        std::string listed;
        char w[64];
        for (u32 i = 0; i < n; i++) if (e[i].form == id || kind == 'A') std::snprintf(w, sizeof w, "%08X %.1f %.0f s; ", e[i].mgef, (double)e[i].mag, (double)e[i].left), listed += w;
        if (kind == 'K') (void)perk("removeperk");
        else if (kind == 'B') osk_quest_add_spell(ig_qs(), IG_PLAYER, id, 0);
        else if (kind == 'W') (void)osk_inv_equip(id, 0);
        else osk_inv_end_effects();
        if (!given) osk_inv_remove(osk_inv_player(), id, 1);
        ig_idle(20);
        std::printf("THING\t%c\t%08X\t%s\t%d\t%s\t%s\t%s\n", kind, id, it.name, r, differ(a, b).c_str(), listed.c_str(), differ(a, values()).c_str());
    }
}

// What comes of casting: OSK_SWEEP_SPELLS=FILE names them ("S form" a spell or power, "C form" a scroll, "V form" a shout, "E form" an
// enchanted weapon he strikes or shoots with, "P form" a poison on his blade, "T form" a staff), each cast by the player at a bandit before him. SPELL kind form tab what happened tab what it took of his magicka tab the most and
// the least his own values went from before tab the bandit's tab the effects seen on him tab on the bandit. scripts/spells_sweep.py.
static std::map<std::string, std::pair<f32, f32>> s_span[2];
static f32 s_av0[2][OSK_AV_NAMED_COUNT];
static std::map<std::string, std::string> s_eff[2];
static f32 s_drawn, s_last;
static void span_look(u32 foe, bool first) {
    for (int w = 0; w < 2; w++)
        for (int i = 0; i < OSK_AV_NAMED_COUNT; i++) {
            f32 v = 0.f;
            if (!w && i >= 24 && i < 27) v = osk_app_player_get_av(i);
            else (void)osk_quest_actor_value(ig_qs(), w ? foe : IG_PLAYER, i, 0, &v);
            if (first) { s_av0[w][i] = v; continue; }
            const f32 d = v - s_av0[w][i];
            if (std::fabs(d) < 0.009f) continue;
            auto &r = s_span[w][osk_av_names[i]];
            r.first = std::fmin(r.first, d), r.second = std::fmax(r.second, d);
        }
    const f32 m = osk_app_player_get_av(25);
    if (!first && m < s_last) s_drawn += s_last - m;
    s_last = m;
    const OskMagic *g = app_magic_state();
    for (u32 i = 0; g && i < OSK_MAGIC_MAX_ACTIVE; i++) {
        const OskMagicActive &a = g->active[i];
        if (!a.kind || (a.target && a.target != foe)) continue;
        char k[16], t[64];
        std::snprintf(k, sizeof k, "%08X", (unsigned)a.mgef);
        std::snprintf(t, sizeof t, "%.1f %.0f s", (double)a.magnitude, (double)a.remaining);
        s_eff[a.target != 0].emplace(k, t);
    }
}
static std::string span_say(int w) {
    std::string t;
    char b[96];
    for (auto &e : s_span[w]) std::snprintf(b, sizeof b, "%s%s%+.2f/%+.2f", t.empty() ? "" : " ", e.first.c_str(), (double)e.second.first, (double)e.second.second), t += b;
    return t;
}
static std::string eff_say(int w) {
    std::string t;
    for (auto &e : s_eff[w]) t += e.first + " " + e.second + "; ";
    return t;
}
static bool bow_of(u32 form) { OskItemInfo it{}; return osk_items_get(form, &it) && (it.anim_type == 7 || it.anim_type == 9 || it.anim_type == 12); }
static void check_spells(const char *file) {
    std::ifstream f(file);
    char kind;
    std::string form;
    ig_console("tgm"); // (mortal again)
    ig_console("tcai"); // (nobody strikes him meanwhile)
    const IgV3 home = ig_player();
    f32 hd = 0.f;
    for (int k = 0; k < 16; k++) { // where he sees farthest
        const f32 h = (f32)k * 0.3927f;
        if (ig_ray_clear({home.x, home.y, home.z + 100.f}, {home.x + 900.f * std::sin(h), home.y + 900.f * std::cos(h), home.z + 100.f})) { hd = h; break; }
    }
    while (f >> kind >> form) {
        const u32 id = (u32)std::strtoul(form.c_str(), nullptr, 16);
        std::printf("  casts %c %08X\n", kind, id);
        app_magic_time_passes(1e6f);
        quiet();
        ig_stand(home, hd);
        for (int av : {24, 25, 26}) osk_quest_actor_value_set(ig_qs(), IG_PLAYER, osk_av_names[av], OSK_QAV_SET, av == 25 ? 3000.f : 500.f), osk_quest_actor_value_set(ig_qs(), IG_PLAYER, osk_av_names[av], OSK_QAV_MOD, 5000.f);
        ig_idle(2);
        for (int av : {24, 26}) osk_quest_actor_value_set(ig_qs(), IG_PLAYER, osk_av_names[av], OSK_QAV_MOD, -300.f);
        const bool blade = kind == 'P' || (kind == 'E' && !bow_of(id)), item = blade || kind == 'E' || kind == 'T' || kind == 'C';
        const f32 off = blade ? 95.f : 260.f, p[3] = {home.x + off * std::sin(hd), home.y + off * std::cos(hd), home.z + 20.f};
        const u32 foe = osk_quest_spawn(ig_qs(), 0x0001BCD8u, p, hd + 3.14159f, 0);
        const auto body = [&](IgV3 *c) { OskActorState s; if (!osk_actors_get_loaded(foe, &s)) return false; *c = {s.pos[0], s.pos[1], s.pos[2] + 0.55f * (s.cap_height > 0.f ? s.cap_height : 100.f)}; return true; };
        IgV3 at{};
        if (!ig_until(600, [&] { return body(&at) && osk_combatant_get(foe); })) { std::printf("SPELL\t%c\t%08X\tnobody to cast at\t0\t\t\t\t\n", kind, id); continue; }
        if (OskCombatant *c = osk_combatant_get(foe)) c->av.base[OSK_AV_HEALTH] = c->av.cur[OSK_AV_HEALTH] = 20000.f, c->av.base[OSK_AV_MAGICKA] = c->av.cur[OSK_AV_MAGICKA] = c->av.base[OSK_AV_STAMINA] = c->av.cur[OSK_AV_STAMINA] = 5000.f;
        bool had = app_magic_knows(id) != 0;
        if (kind == 'V') {
            osk_quest_add_spell(ig_qs(), IG_PLAYER, id, 1), ig_idle(40); // (its words: OSK_SHOUT_WORDS)
        } else if (kind == 'S' && !had) app_magic_learn(id);
        u32 button = OSK_BTN_R;
        if (item) {
            const u32 hold = kind == 'P' ? 0x12EB7u : id;
            ig_lower(), osk_inv_add(osk_inv_player(), hold, 1, 0);
            if (kind == 'E' && !blade) osk_inv_add(osk_inv_player(), 0x1397Du, 20, 0), osk_inv_equip(0x1397Du, 1);
            osk_inv_equip(hold, 1), app_magic_weapon_taken(), ig_idle(10);
            if (kind == 'P') osk_inv_add(osk_inv_player(), id, 1, 0), osk_inv_apply_poison(hold, id);
            for (int i = 0; i < 3 && !osk_app_combat_info()->weapon_drawn; i++) ig_press(OSK_BTN_SQUARE, 45);
        }
        else ig_arm(kind == 'V' ? IG_SHOUT : IG_SPELL, id);
        if (kind == 'V' || (app_magic_held(1) != id && kind == 'S')) button = OSK_BTN_SQUARE; // (a power: the voice slot)
                app_magic_set_voice_recovery(0.f);
        body(&at), ig_aim(at, 12);
        if (getenv("OSK_SWEEP_TRACE")) {
            const IgV3 me = ig_player();
            OskActorState st;
            osk_actors_get_loaded(foe, &st);
            std::printf("  he stands %.0f away, %+.0f up, drawn %d, dead %d combat %d\n", (double)std::hypot(at.x - me.x, at.y - me.y), (double)(st.pos[2] - me.z), osk_app_combat_info()->weapon_drawn, st.dead, st.combat);
        }
        for (int w = 0; w < 2; w++) s_span[w].clear(), s_eff[w].clear();
        s_drawn = 0.f;
        const OskMagic *g = app_magic_state();
        const u32 casts = g->st.casts, held = item ? id : button == OSK_BTN_SQUARE ? g->shout ? g->shout->form_id : 0u : g->hand[1].spell ? g->hand[1].spell->form_id : 0u;
        span_look(foe, true);
        OskInput in{};
        in.buttons = in.pressed = button;
        const int n = blade ? 6 : kind == 'V' ? 45 : kind == 'E' ? 55 : (int)(30.f * ((g->hand[1].spell && button == OSK_BTN_R ? g->hand[1].spell->charge_time : 0.f) + 1.5f));
        for (int i = 0; i < n; i++) body(&at), ig_step_at(at, in), in.pressed = 0, span_look(foe, false);
        for (int i = 0; i < 75; i++) ig_step(OskInput{}), span_look(foe, false);
        u32 sum = 0;
        f32 left = 0.f;
        bool called = false;
        for (u32 i = 0; osk_app_player_summon(i, &sum, &left); i++) called |= sum == held || kind == 'V';
        std::printf("SPELL\t%c\t%08X\theld %08X casts %u%s\t%.1f\t%s\t%s\t%s\t%s\n", kind, id, held, g->st.casts - casts, called ? " summon" : "", (double)s_drawn, span_say(0).c_str(), span_say(1).c_str(), eff_say(0).c_str(), eff_say(1).c_str());
        std::fflush(stdout);
        if (kind == 'S' && !had) app_magic_unlearn(id);
        if (item) for (u32 f : {id, 0x12EB7u}) if (osk_inv_count(osk_inv_player(), f)) osk_inv_remove(osk_inv_player(), f, 1);
        if (OskCombatant *c = osk_combatant_get(foe)) c->flags |= OSK_CBT_F_DEAD, c->av.cur[OSK_AV_HEALTH] = 0.f;
        osk_actors_command(foe, OSK_ACTOR_CMD_DIE);
        ig_idle(5);
        char line[64];
        std::snprintf(line, sizeof line, "%08x.disable", (unsigned)foe);
        ig_console(line);
        kill_foes();
    }
}

// Every book: OSK_SWEEP_BOOKS=FILE, a BOOK a line. He has it and reads it from his pack: BOOK form tab open, pages, how often he
// could turn, the skills that rose, whether he still has it, whether CIRCLE closes it, the same skills the second time.
static void check_books(const char *file) {
    std::ifstream f(file);
    std::string form;
    const auto skills = [] { std::vector<int> v; for (int i = 6; i < 24; i++) v.push_back([&] { f32 x = 0.f; (void)osk_quest_actor_value(ig_qs(), IG_PLAYER, i, 0, &x); return (int)std::lround(x); }()); return v; };
    const auto rose = [](const std::vector<int> &a, const std::vector<int> &b) {
        std::string s;
        for (size_t i = 0; i < a.size(); i++) if (a[i] != b[i]) s += std::string(s.empty() ? "" : " ") + osk_av_names[i + 6] + (b[i] > a[i] ? "+" : "") + std::to_string(b[i] - a[i]);
        return s;
    };
    while (f >> form) {
        const u32 id = (u32)std::strtoul(form.c_str(), nullptr, 16);
        std::printf("  book %08X\n", id);
        osk_inv_add(osk_inv_player(), id, 1, 0);
        ig_idle(3);
        std::string gain[2];
        int open = 0, pages = 0, turns = 0, shut = 1;
        u32 lost = 0;
        bool blank = false, names = false;
        s32 has = 0;
        for (int again = 0; again < 2; again++) {
            const std::vector<int> a = skills();
            const int up = osk_ui_read_book(id);
            if (up) osk_app_pause(1);
            ig_idle(20);
            if (!again) {
                open = up, pages = 0;
                const std::string text = up ? osk_ui_book_text(&lost) : "";
                names = text.find("<Alias.") != std::string::npos || text.find("<Alias=Player") != std::string::npos || text.find("<Global") != std::string::npos;
                int in = 0, seen = 0;
                for (char c : text) in += c == '<' ? 1 : 0, seen += !in && (unsigned char)c > ' ', in -= c == '>' && in ? 1 : 0;
                blank = up && !seen;
                for (int left = -1; up && turns < 200; turns++) {
                    int at = left;
                    pages = osk_ui_book_pages(&at);
                    if (at == left) break;
                    left = at, ig_press(OSK_BTN_RIGHT, 8);
                }
            }
            for (int k = 0; k < 5 && osk_ui_active(); k++) ig_press(OSK_BTN_CIRCLE, 12);
            ig_menus_close();
            shut = shut && !osk_ui_active();
            if (up) osk_app_pause(0);
            ig_idle(10);
            gain[again] = rose(a, skills());
            has = osk_inv_count(osk_inv_player(), id);
            if (again || !has) break;
        }
        osk_inv_remove(osk_inv_player(), id, has);
        std::printf("BOOK\t%08X\t%d\t%d\t%d\t%s\t%d\t%d\t%s\t%u\t%d\t%d\n", id, open, pages, turns, gain[0].c_str(), (int)has, shut, gain[1].c_str(), (unsigned)lost, blank, names);
        std::fflush(stdout);
    }
}

// Every word wall: OSK_SWEEP_WALLS=FILE, "trigger three-words I|W cell-or-world three-look-targets trigger" a line. He stands before it. WALL trigger
// tab what he knew of the word, what he knows then, seconds, how near he stood, what he was told.
static void check_walls(const char *file) {
    std::ifstream f(file);
    std::string ref, word[3], kind, place;
    IgV3 look3[3], at;
    while (f >> ref >> word[0] >> word[1] >> word[2] >> kind >> place >> look3[0].x >> look3[0].y >> look3[0].z >> look3[1].x >> look3[1].y >> look3[1].z >> look3[2].x >> look3[2].y >> look3[2].z >> at.x >> at.y >> at.z) {
        const u32 trigger = (u32)std::strtoul(ref.c_str(), nullptr, 16), where = (u32)std::strtoul(place.c_str(), nullptr, 16);
        std::printf("  wall %08X\n", trigger);
        const auto knows = [&] { std::string s; for (const std::string &w : word) s += (char)('0' + (int)osk_quest_word_state(ig_qs(), (u32)std::strtoul(w.c_str(), nullptr, 16))); return s; };
        const std::string before = knows();
        IgV3 look = look3[0]; // of the word that is next
        for (size_t k = 0; k < 2 && before[k] != '0'; k++) look = look3[k + 1];
        const f32 away = std::hypot(at.x - look.x, at.y - look.y), h = std::atan2(look.x - at.x, look.y - at.y);
        // from where its trigger is, 150 units before what he looks at
        IgV3 p = away > 150.f ? IgV3{look.x - 150.f * std::sin(h), look.y - 150.f * std::cos(h), at.z} : at;
        if (!ig_travel(kind == "I" ? 0 : where, kind == "I" ? where : 0, IgV3{at.x, at.y, at.z + 20.f}, h, true)) { std::printf("WALL\t%08X\t%s\t%s\t0\t0\tnever there\n", trigger, before.c_str(), before.c_str()); continue; }
        ig_idle(60);
        char line[64];
        for (const OskActorState &a : ig_actors()) std::snprintf(line, sizeof line, "%08x.disable", (unsigned)a.ref_id), ig_console(line);
        quiet();
        const f32 z = floor_under({p.x, p.y, std::fmax(at.z, look.z)}, 300.f, 900.f);
        if (z > -1e8f) p.z = z;
        std::string told;
        int i = 0;
        for (int k = 0; k < 24 && knows() == before && i < 1500; k++) { // the first place there is where he keeps standing near it
            const f32 u = h + (f32)((k % 8 + 1) / 2) * (k & 1 ? 0.8f : -0.8f), off = 130.f - 40.f * (f32)(k / 8);
            const IgV3 at_ = {look.x - off * std::sin(u), look.y - off * std::cos(u), look.z};
            const f32 low = floor_under({at_.x, at_.y, look.z}, 20.f, 260.f);
            if (low < -1e8f) continue;
            ig_stand({at_.x, at_.y, low + 8.f}, u);
            ig_idle(10);
            if (ig_dist(ig_player(), look) > 198.f) continue;
            for (int s = 0; s < 450 && knows() == before; s++, i++) ig_step(OskInput{});
        }
        ig_idle(150);
        told = ig_notices();
        std::printf("WALL\t%08X\t%s\t%s\t%.1f\t%.0f\t%s\n", trigger, before.c_str(), knows().c_str(), (double)((f32)i / 30.f), (double)ig_dist(ig_player(), look), told.c_str());
        std::fflush(stdout);
        quiet();
    }
}

// Every kind of foe: OSK_SWEEP_FOES=FILE, a base (NPC_) a line. Each comes up 600 units before the player, who stands there and has
// all the health he needs. FOE base name tab hostile by nature, seconds until it fights, until he is hurt for the first time, how near
// it came, how much he lost in the time it had, what his blows took from it, whether it died of having no health left, how high the body lies.
// scripts/foes_sweep.py makes the list and names the odd ones.
static void check_foes(const char *file) {
    std::ifstream f(file);
    std::string form;
    ig_console("tgm"); // (mortal again)
    IgV3 home = ig_player();
    f32 hd = 0.f, flat = 1e9f;
    const auto drop = [](IgV3 o, f32 h) { // the unevenest step on the 900 units that way
        f32 most = 0.f, z = o.z;
        for (f32 d = 60.f; d <= 900.f; d += 60.f) {
            const f32 f = floor_under({o.x + d * std::sin(h), o.y + d * std::cos(h), o.z}, 400.f, 800.f);
            most = std::fmax(most, std::fmax(std::fabs(f - z), 0.5f * std::fabs(f - o.z))), z = f;
        }
        return ig_ray_clear({o.x, o.y, o.z + 60.f}, {o.x + 900.f * std::sin(h), o.y + 900.f * std::cos(h), z + 60.f}) ? most : 1e9f;
    };
    const IgV3 mid = home;
    for (int k = 0; k < 289 && flat > 12.f; k++) { // open and level ground
        IgV3 o = {mid.x + 250.f * (f32)(k % 17 - 8), mid.y + 250.f * (f32)(k / 17 - 8), mid.z};
        o.z = floor_under(o, 1500.f, 3000.f);
        f32 wet[8];
        u32 open = 0;
        const u32 waters = osk_world_water_surfaces(nullptr, o.x, o.y, wet, &open);
        if (o.z < -1e8f || std::any_of(wet, wet + std::min(waters, 8u), [&](f32 w) { return w > o.z && w < o.z + 2000.f; })) continue;
        for (int i = 0; i < 16; i++) {
            const f32 u = drop(o, (f32)i * 0.3927f);
            if (u < flat) flat = u, hd = (f32)i * 0.3927f, home = o;
        }
    }
    std::printf("  foes come from %.1f of %.0f %.0f %.0f, uneven by %.0f\n", (double)hd, (double)home.x, (double)home.y, (double)home.z, (double)flat);
    char line[64];
    for (const OskActorState &a : ig_actors()) // (who lives here would join in)
        std::snprintf(line, sizeof line, "%08x.disable", (unsigned)a.ref_id), ig_console(line);
    const auto well = [](f32 max) { osk_quest_actor_value_set(ig_qs(), IG_PLAYER, "Health", OSK_QAV_SET, max), osk_quest_actor_value_set(ig_qs(), IG_PLAYER, "Health", OSK_QAV_MOD, 50000.f); };
    while (f >> form) {
        const u32 base = (u32)std::strtoul(form.c_str(), nullptr, 16);
        std::printf("  foe %08X\n", base);
        quiet();
        app_magic_time_passes(1e5f);
        ig_stand(home, hd);
        well(500.f); // (little, or he mends faster than poison harms)
        ig_lower();
        f32 p[3] = {home.x + 600.f * std::sin(hd), home.y + 600.f * std::cos(hd), home.z + 60.f};
        const f32 z = floor_under({p[0], p[1], p[2]}, 300.f, 1000.f);
        if (z > -1e8f) p[2] = z + 5.f;
        const u32 foe = osk_quest_spawn(ig_qs(), base, p, hd + 3.14159f, 0);
        OskActorState s{};
        if (!ig_until(900, [&] { return osk_actors_get_loaded(foe, &s) && osk_combatant_get(foe); })) { std::printf("FOE\t%08X\tnever came up\n", base); continue; }
        OskCombatant *c = osk_combatant_get(foe);
        const int undying = (c->flags & OSK_CBT_F_ESSENTIAL) != 0;
        const int nature = osk_quest_actor_hostile_by_nature(ig_qs(), foe, s.npc_id);
        f32 fights = -1.f, hurt = -1.f, near = 1e9f, lost = 0.f, was = osk_app_player_get_av(24);
        for (int i = 0; i < 30 * 25; i++) { // (who is on his guard only is struck at once)
            ig_step(OskInput{});
            if (!osk_actors_get_loaded(foe, &s) || !(c = osk_combatant_get(foe))) break;
            const f32 h = osk_app_player_get_av(24);
            if (fights < 0.f && c->flags & OSK_CBT_F_IN_COMBAT) fights = (f32)i / 30.f;
            lost += std::fmax(was - h, 0.f), was = h;
            if (lost > 1.f && hurt < 0.f) hurt = (f32)i / 30.f;
            if (h < 350.f) well(500.f), was = osk_app_player_get_av(24);
            near = std::fmin(near, ig_dist({s.pos[0], s.pos[1], s.pos[2]}, ig_player()));
            if ((!nature && i > 60) || (hurt >= 0.f && (f32)i / 30.f > hurt + 4.f)) break;
        }
        f32 took = 0.f;
        if ((c = osk_combatant_get(foe))) {
            well(20000.f);
            c->av.base[OSK_AV_HEALTH] = std::fmax(c->av.base[OSK_AV_HEALTH], 5000.f), c->av.cur[OSK_AV_HEALTH] = 5000.f;
            const IgFight r = ig_fight(foe, IG_SWORD, 100.f, 6, true);
            c = osk_combatant_get(foe);
            took = std::fmax(r.before - r.after, c && c->last_hit_t < 10.f ? 1.f : 0.f); // (a troll mends as fast)
            well(20000.f);
            for (int k = 0; k < 4 && (c = osk_combatant_get(foe)) && !osk_actors_is_dead(foe) && !undying; k++) c->av.cur[OSK_AV_HEALTH] = 3.f, ig_fight(foe, IG_SWORD, 100.f, 8, true);
        }
        const bool by_blow = osk_actors_is_dead(foe);
        ig_idle(120);
        f32 up = 0.f;
        if (osk_actors_get_loaded(foe, &s)) up = s.pos[2] - floor_under({s.pos[0], s.pos[1], s.pos[2]}, 200.f, 3000.f);
        std::printf("FOE\t%08X\t%d\t%.1f\t%.1f\t%.0f\t%.0f\t%.0f\t%d\t%.0f\t%d\n", base, nature, (double)fights, (double)hurt, (double)near, (double)lost, (double)took, by_blow, (double)up, undying);
        std::fflush(stdout);
        std::snprintf(line, sizeof line, "%08x.disable", (unsigned)foe);
        ig_console(line);
        kill_foes();
    }
}

// ----------------------------------------------------------------
static void visit() {
    static bool s_first = true;
    const IgV3 p0 = ig_player();
    if (s_first || (here() && ig_dist(p0, P->at) > 200.f)) ig_travel(P->inside ? IG_TAMRIEL : P->form, 0, P->inside ? IgV3{21600.f, -45600.f, -1e30f} : P->at, P->heading, true);
    s_first = false;
    if (!back_in()) { problem("load", P->form, P->at, "it never comes, he is in %08X", ig_frame()->location_form); return; }
    ig_idle(30);
    quiet();
    nav_load();
    if (P->sealed && !s_tri.empty()) { // no door leads in: he begins on the floor nearest its middle
        const Tri *best = nullptr;
        for (const Tri &t : s_tri)
            if (area(t) > 2000.f && floor_under(t.mid, 60.f, 100.f) > -1e8f && (!best || ig_dist(t.mid, P->at) < ig_dist(best->mid, P->at))) best = &t;
        if (best) P->at = best->mid, ig_stand({P->at.x, P->at.y, P->at.z + 8.f}, 0.f);
    }
    std::printf("  %zu navmesh triangles\n", s_tri.size());
    if (const char *things = getenv("OSK_SWEEP_THINGS")) { check_things(things); return; }
    if (const char *spells = getenv("OSK_SWEEP_SPELLS")) { check_spells(spells); return; }
    if (const char *books = getenv("OSK_SWEEP_BOOKS")) { check_books(books); return; }
    if (const char *walls = getenv("OSK_SWEEP_WALLS")) { check_walls(walls); return; }
    if (const char *foes = getenv("OSK_SWEEP_FOES")) { check_foes(foes); return; }
    if (wants("floor")) check_floor();
    if (wants("spawn")) check_spawns();
    if (wants("island")) check_islands();
    if (wants("wake")) check_wake();
    if (!back_in()) return;
    kill_foes();
    if (wants("talk") || (!s_only.empty() && wants("lines"))) check_talk();
    if (!back_in()) return;
    if (wants("hidden")) check_hidden();
    if (wants("use")) check_use();
    if (const char *at = getenv("OSK_SWEEP_PROBE")) { // x,y,z: the floors and the navmesh round it
        float x = 0.f, y = 0.f, z = 0.f;
        std::sscanf(at, "%f,%f,%f", &x, &y, &z);
        for (int j = 4; j >= -4; j--) {
            for (int i = -4; i <= 4; i++) {
                const IgV3 q = {(f32)x + 48.f * (f32)i, (f32)y + 48.f * (f32)j, (f32)z};
                const s32 t = tri_at(q, 4.f);
                std::printf(" %6.0f/%-6.0f", (double)floor_under(q, 100.f, 600.f), t < 0 ? 0. : (double)s_tri[(size_t)t].mid.z);
            }
            std::printf("\n");
        }
    }
    if (wants("take")) check_take();
    if (wants("trap")) check_traps();
    if (wants("walk")) check_walk();
    if (wants("door")) check_doors();
    if (wants("auto")) check_auto();
    if (wants("step")) check_step();
}

int main(int argc, char **argv) {
    std::string data, list, save;
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string a = argv[i];
        if (a == "--data") data = argv[i + 1];
        else if (a == "--places") list = argv[i + 1];
        else if (a == "--only") s_only = argv[i + 1];
        else if (a == "--save") save = argv[i + 1];
    }
    if (data.empty() || list.empty()) { std::fprintf(stderr, "world_sweep --data DIR --places FILE [--only floor,spawn,island,wake,talk,use,take,trap,walk,door,auto,step] [--save FILE]\n"); return 2; }
    if (data.back() != '/') data += '/';
    std::vector<Place> places;
    std::ifstream f(list);
    for (std::string line; std::getline(f, line);) {
        std::istringstream in(line);
        std::string what, form;
        in >> what >> form;
        if (what == "T" && !places.empty()) {
            Thing t{(u32)std::strtoul(form.c_str(), nullptr, 16), ""};
            in >> t.kind;
            places.back().things.push_back(t);
        } else if (what == "I" || what == "N" || what == "M") {
            Place p{};
            p.inside = what != "M", p.sealed = what == "N", p.form = (u32)std::strtoul(form.c_str(), nullptr, 16);
            in >> p.at.x >> p.at.y >> p.at.z >> p.heading;
            std::getline(in >> std::ws, p.name);
            places.push_back(p);
        }
    }
    if (places.empty()) { std::fprintf(stderr, "no places in %s\n", list.c_str()); return 2; }
    if (!ig_boot(data, IG_TAMRIEL, {21600.f, -45600.f, -1e30f}, 0.f, 12.f)) { std::fprintf(stderr, "the game does not start\n"); return 3; }
    if (!save.empty()) { // a game past the opening: else its cart ride begins near Helgen and takes the pad away
        std::vector<u8> d(8u << 20);
        const s64 n = osk_save_read_file(save.c_str(), d.data(), (u32)d.size());
        const u32 done = ig_idle(1)->transitions_done;
        if (n <= 0 || osk_app_load_state(d.data(), (u32)n) != OSK_OK || !ig_settle(done)) { std::fprintf(stderr, "cannot load %s\n", save.c_str()); return 3; }
        ig_idle(60);
    }
    OskGameSettings gs;
    osk_game_settings_defaults(&gs);
    s_cap = {gs.radius, gs.height};
    ig_read_boxes(true);
    ig_hurry(true);
    ig_idle(120);
    ig_console("tgm");
    ig_console("player.setav carryweight 100000");
    for (size_t i = 0; i < places.size(); i++) {
        P = &places[i];
        std::printf("@@ BEGIN %zu %s\n", i, P->name.c_str());
        std::fflush(stdout);
        const u64 t0 = osk_time_us();
        visit();
        std::printf("@@ END %zu %.0f ms\n", i, (double)(osk_time_us() - t0) / 1000.);
        std::fflush(stdout);
    }
    std::printf("SWEEP %zu places, %u problems\n", places.size(), s_found);
    std::fflush(stdout);
    _exit(0); // (the game's own shutdown is tested elsewhere)
}
