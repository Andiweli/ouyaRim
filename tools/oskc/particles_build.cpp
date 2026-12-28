// T-PARTICLES: NIF particle systems -> OSPS emitters. See particles_build.h and osk/particles.h for the rules.
#include "particles_build.h"

#include "matanim.h"
#include "mesh.h"
#include "util.h"

#include <osk/hash.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <set>

namespace oska {

namespace {

void m34_mul(const f32 *a, const f32 *b, f32 *r) {
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) r[i * 4 + j] = a[i * 4] * b[j] + a[i * 4 + 1] * b[4 + j] + a[i * 4 + 2] * b[8 + j];
        r[i * 4 + 3] = a[i * 4] * b[3] + a[i * 4 + 1] * b[7] + a[i * 4 + 2] * b[11] + a[i * 4 + 3];
    }
}
void m34_point(const f32 *m, const f32 *p, f32 *o) {
    for (int i = 0; i < 3; i++) o[i] = m[i * 4] * p[0] + m[i * 4 + 1] * p[1] + m[i * 4 + 2] * p[2] + m[i * 4 + 3];
}
void m34_dir(const f32 *m, const f32 *p, f32 *o) {
    for (int i = 0; i < 3; i++) o[i] = m[i * 4] * p[0] + m[i * 4 + 1] * p[1] + m[i * 4 + 2] * p[2];
}
f32 m34_scale(const f32 *m) {  // mean column length (uniform scale in NIF)
    f32 s = 0;
    for (int j = 0; j < 3; j++) s += std::sqrt(m[j] * m[j] + m[4 + j] * m[4 + j] + m[8 + j] * m[8 + j]);
    return s / 3.f;
}
f32 len3(const f32 *v) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }
bool finite_all(const f32 *v, int n) {
    for (int i = 0; i < n; i++) if (!std::isfinite(v[i])) return false;
    return true;
}
u16 unorm16(f32 v) { return (u16)std::lround(std::max(0.f, std::min(1.f, v)) * 65535.f); }

}  // namespace

void PsysBuildStats::add(const PsysBuildStats &o) {
    systems += o.systems;
    converted += o.converted;
    for (auto &kv : o.skipped) skipped[kv.first] += kv.second;
    for (auto &kv : o.unhandled) unhandled[kv.first] += kv.second;
    for (auto &kv : o.emitters) emitters[kv.first] += kv.second;
    for (auto &kv : o.modifiers) modifiers[kv.first] += kv.second;
    birth_keyed += o.birth_keyed;
    vis_keyed += o.vis_keyed;
    burst += o.burst;
    subtex += o.subtex;
    addon += o.addon;
}

// What the controllers that need no clip do to its modifiers, and how strong its shader is then: all of it on one clock, which
// goes round once in the time the longest of them takes.
struct OwnTime { NifParticleSystem::Clip c; std::vector<std::array<f32, 2>> alpha; NifShaderAnim t; bool any = false; };
static OwnTime psys_own(const NifParticleSystem &ps, const std::vector<std::array<f32, 2>> &alpha) {
    OwnTime o;
    if (ps.own.empty()) return o;
    auto len = [](const NifShaderAnim &a) { return std::max(a.stop - a.start, 0.f) / (a.frequency > 0.f ? a.frequency : 1.f); };
    f32 all = 0.f;
    bool round = false;
    auto look = [&](const NifShaderAnim &a) { all = std::max(all, a.cycle() == 1 ? 2.f * len(a) : len(a)), round |= a.cycle() != 2; };
    for (const auto &x : ps.own) look(x.a);
    if (!alpha.empty()) look(ps.own_alpha);
    // its keys over that time, again and again if it is shorter and goes round
    auto spread = [&](const NifShaderAnim &a, const std::vector<std::array<f32, 2>> &k, bool steps) {
        std::vector<std::array<f32, 2>> r;
        const f32 l = len(a), by = a.frequency > 0.f ? a.frequency : 1.f;
        const int times = a.cycle() != 2 && l > 1e-3f ? std::min(16, (int)std::ceil(all / l - 0.01f)) : 1;
        auto at = [&](f32 t) {
            size_t i = 0;
            while (i < k.size() && k[i][0] <= t) i++;
            if (!i || i == k.size() || steps) return i ? k[i - 1][1] : k[0][1];
            const f32 d = k[i][0] - k[i - 1][0];
            return d > 1e-6f ? k[i - 1][1] + (k[i][1] - k[i - 1][1]) * (t - k[i - 1][0]) / d : k[i][1];
        };
        for (int n = 0; n < times; n++) {
            const bool back = a.cycle() == 1 && n % 2;
            const f32 from = (f32)n * l;
            auto add = [&](f32 t, f32 v) { if (t <= all + 1e-3f) r.push_back({t, v}); };
            add(from, at(back ? a.stop : a.start));
            for (size_t i = 0; i < k.size(); i++) {
                const auto &x = k[back ? k.size() - 1 - i : i];
                if (x[0] <= a.start || x[0] >= a.stop) continue;
                const f32 v = back && steps ? (k.size() - 1 - i ? k[k.size() - 2 - i][1] : x[1]) : x[1];
                add(from + (back ? a.stop - x[0] : x[0] - a.start) / by, v);
            }
            if (!steps) add(from + l, at(back ? a.start : a.stop));
        }
        return r;
    };
    for (const auto &x : ps.own) {
        std::vector<std::array<f32, 2>> k;
        if (x.works) {
            for (const auto &q : x.on) k.push_back({q.first, (f32)q.second});
            auto &w = o.c.works[x.whose];
            w.clear();
            for (const auto &q : spread(x.a, k, true)) if (w.empty() || w.back().second != (q[1] > 0.5f)) w.push_back({q[0], (u8)(q[1] > 0.5f)});
        } else {
            std::vector<OskMatAnimKey> s;
            if (!sample_shader_anim(x.a, false, 0.02f, 16, s, nullptr, nullptr) || s.empty()) continue;
            for (const auto &q : s) k.push_back({q.time, q.value[0]});
            NifShaderAnim &p = o.c.pull[x.whose];
            p.interp_type = "NiFloatInterpolator", p.source = NifShaderAnim::EFFECT_FLOAT, p.key_type = 1;
            p.frequency = 1.f, p.stop = all, p.keys.clear();
            for (const auto &q : spread(x.a, k, false)) p.keys.push_back(q[0]), p.keys.push_back(q[1]);
            p.key_count = (u32)(p.keys.size() / 2);
        }
    }
    if (!alpha.empty()) o.alpha = spread(ps.own_alpha, alpha, false);
    o.t.flags = (u16)((round ? 0u : 2u) << 1), o.t.frequency = 1.f, o.t.start = 0.f, o.t.stop = all;
    o.c.seq_cycle = round ? 0u : 2u, o.c.seq_stop = all;
    o.any = true;
    return o;
}

// What the model's clips do to the emitter (OskPsysClip). `rate`: its birth rate as converted.
struct Led { u32 force; f32 strength; }; // a modifier that clips drive: its force and what that does while it works
static void psys_clips(const NifParticleSystem &ps, f32 rate, f32 sys_scale, const std::map<std::string, Led> &force_of, const f32 place[12], const OwnTime &itself, PsysEmitterOut &out) {
    auto keys = [](const NifShaderAnim &a, u32 max, std::vector<std::array<f32, 2>> &to) {
        std::vector<OskMatAnimKey> k;
        if (a.interp_type.empty() || !sample_shader_anim(a, false, 0.02f, max, k, nullptr, nullptr)) return;
        for (const OskMatAnimKey &x : k) to.push_back({x.time, x.value[0]});
    };
    auto put = [&](u32 name, const NifShaderAnim &t, std::vector<std::array<f32, 2>> al, const std::vector<std::array<f32, 2>> &ra,
                   std::vector<PsysEmitterOut::Clip::Drive> dr = {}) {
        PsysEmitterOut::Clip c;
        c.drives = std::move(dr);
        c.c.name = name;
        c.c.alpha_count = (u8)al.size(), c.c.rate_count = (u8)ra.size();
        c.c.cycle = (u8)std::min<u32>(t.cycle(), 2);
        c.c.frequency = t.frequency > 0.f ? t.frequency : 1.f, c.c.start = t.start, c.c.stop = t.stop;
        c.keys = std::move(al);
        c.keys.insert(c.keys.end(), ra.begin(), ra.end());
        out.clips.push_back(std::move(c));
    };
    // what else the clips drive: only what one of them has otherwise than the record
    auto drives_of = [&](const NifParticleSystem::Clip &c) {
        std::vector<PsysEmitterOut::Clip::Drive> r;
        auto one = [&](u32 what, const NifShaderAnim &a, f32 by) {
            std::vector<std::array<f32, 2>> k;
            keys(a, 16, k);
            for (auto &x : k) x[1] *= by;
            if (!k.empty()) r.push_back({(u8)what, k});
        };
        one(OSK_PSYS_DRIVE_SPEED, c.speed, sys_scale), one(OSK_PSYS_DRIVE_RADIUS, c.radius, sys_scale), one(OSK_PSYS_DRIVE_LIFE, c.life, 1.f);
        for (const auto &f : force_of) {
            const u8 what = (u8)(OSK_PSYS_DRIVE_FORCE + f.second.force);
            const auto g = c.pull.find(f.first);
            const auto on = c.works.find(f.first);
            std::vector<std::array<f32, 2>> k;
            if (g != c.pull.end()) keys(g->second, &c == &itself.c ? 64 : 16, k);
            for (auto &x : k) x[1] *= sys_scale * 1.6f;
            if (on != c.works.end()) {
                if (k.empty()) k.push_back({on->second[0].first, f.second.strength});
                const std::vector<std::array<f32, 2>> full = k;
                auto at = [&](f32 t) {
                    size_t i = 1;
                    while (i < full.size() && full[i][0] < t) i++;
                    if (t <= full[0][0] || i == full.size()) return t <= full[0][0] ? full[0][1] : full.back()[1];
                    const f32 d = full[i][0] - full[i - 1][0];
                    return full[i - 1][1] + (full[i][1] - full[i - 1][1]) * (d > 0.f ? (t - full[i - 1][0]) / d : 1.f);
                };
                k.clear();
                for (size_t i = 0; i < on->second.size(); i++) { // between two switches: as strong as ever, or nothing
                    const f32 from = on->second[i].first, to = i + 1 < on->second.size() ? on->second[i + 1].first : 1e9f;
                    const f32 by = on->second[i].second ? 1.f : 0.f;
                    k.push_back({from, at(from) * by});
                    for (const auto &x : full) if (x[0] > from && x[0] < to) k.push_back({x[0], x[1] * by});
                    if (to < 1e9f) k.push_back({to, at(to) * by});
                }
                k.erase(std::unique(k.begin(), k.end()), k.end());
            }
            if (!k.empty()) r.push_back({what, k});
        }
        // where the emitter goes, in the space of the mesh: place x (what moves it in the model) x place's inverse
        const size_t np = c.place.size();
        std::vector<std::array<f32, 12>> by(np);
        f32 far = std::fabs(out.e.xform[3]) + std::fabs(out.e.xform[7]) + std::fabs(out.e.xform[11]) + out.e.dims[0] + out.e.dims[1] + out.e.dims[2];
        for (size_t i = 0; i + 3 < out.points.size(); i += 4) far = std::max(far, len3(&out.points[i]));
        for (size_t i = 0; i < np; i++) {
            for (int k = 0; k < 12; k++) by[i][(size_t)k] = c.place[i][(size_t)k + 1];
            if (c.place_out) continue;
            const f32 *m = by[i].data();
            const f32 s2 = place[0] * place[0] + place[4] * place[4] + place[8] * place[8];
            f32 t[12];
            for (int r2 = 0; r2 < 3; r2++) { // (place turns and has one scale)
                for (int k = 0; k < 4; k++) t[r2 * 4 + k] = place[r2 * 4] * m[k] + place[r2 * 4 + 1] * m[4 + k] + place[r2 * 4 + 2] * m[8 + k];
                t[r2 * 4 + 3] += place[r2 * 4 + 3];
            }
            for (int r2 = 0; r2 < 3; r2++) {
                for (int k = 0; k < 3; k++)
                    by[i][(size_t)(r2 * 4 + k)] = (t[r2 * 4] * place[k * 4] + t[r2 * 4 + 1] * place[k * 4 + 1] + t[r2 * 4 + 2] * place[k * 4 + 2]) / std::max(s2, 1e-9f);
                f32 o = t[r2 * 4 + 3];
                for (int k = 0; k < 3; k++) o -= by[i][(size_t)(r2 * 4 + k)] * place[k * 4 + 3];
                by[i][(size_t)(r2 * 4 + 3)] = o;
            }
        }
        for (int k = 0; np && k < 12; k++) {
            const bool turn = k % 4 != 3;
            const f32 rest = turn && k % 5 == 0 ? 1.f : 0.f;
            const f32 fine = turn ? 0.25f / std::min(std::max(far, 5.f), 500.f) : 0.1f;
            std::vector<std::array<f32, 2>> v; // straight lines through what is there, so much off at most
            size_t from = 0;
            auto at = [&](size_t i) { return by[i][(size_t)k]; };
            v.push_back({c.place[0][0], at(0)});
            for (size_t i = 2; i < np; i++) {
                bool fits = true;
                for (size_t j = from + 1; j < i && fits; j++) {
                    const f32 u = (f32)(j - from) / (f32)(i - from);
                    fits = std::fabs(at(from) + (at(i) - at(from)) * u - at(j)) < fine;
                }
                if (!fits) from = i - 1, v.push_back({c.place[from][0], at(from)});
            }
            v.push_back({c.place.back()[0], at(np - 1)});
            bool still = true;
            for (const auto &x : v) still &= std::fabs(x[1] - rest) < fine;
            const u32 what = turn ? OSK_PSYS_DRIVE_TURN + (u32)(k / 4 * 3 + k % 4) : OSK_PSYS_DRIVE_X + (u32)(k / 4);
            if (!still && v.size() < 200) r.push_back({(u8)what, v});
            else if (!still) printf("particles: %s: its emitter's way takes %zu keys: left where it rests\n", ps.name.c_str(), v.size());
        }
        return r;
    };
    auto own_of = [&](u32 what) {
        return what == OSK_PSYS_DRIVE_SPEED ? out.e.speed : what == OSK_PSYS_DRIVE_RADIUS ? out.e.radius : what == OSK_PSYS_DRIVE_LIFE ? out.e.life
             : what >= OSK_PSYS_DRIVE_FORCE ? out.forces[what - OSK_PSYS_DRIVE_FORCE].strength
             : what >= OSK_PSYS_DRIVE_TURN && !((what - OSK_PSYS_DRIVE_TURN) % 4u) ? 1.f : 0.f;
    };
    std::set<u32> driven;
    auto drives = [&](const NifParticleSystem::Clip &c) {
        for (const auto &d : drives_of(c))
            for (const auto &k : d.keys)
                if (std::fabs(k[1] - own_of(d.what)) > (d.what >= OSK_PSYS_DRIVE_TURN && d.what < OSK_PSYS_DRIVE_FORCE ? 0.f : 0.005f + 0.01f * std::fabs(own_of(d.what)))) driven.insert(d.what);
    };
    for (const auto &c : ps.clips) drives(c);
    if (itself.any) drives(itself.c);
    bool light = false, births = false;
    const f32 rest = ps.mat.effect_emissive[3];
    for (const auto &c : ps.clips) {
        std::vector<std::array<f32, 2>> al, ra;
        keys(c.alpha, 16, al);
        keys(c.rate, 16, ra);
        if (c.has_on && (!c.on_keys.empty() || !c.on)) { // shown and hidden: the rate or none
            f32 most = 0.f;
            for (const auto &k : ra) most = std::max(most, k[1]);
            if (ra.empty()) most = rate;
            ra.clear();
            if (c.on_keys.empty()) ra.push_back({0.f, 0.f});
            for (size_t i = 0; i < c.on_keys.size() && ra.size() < 30; i++) {
                const f32 v = c.on_keys[i].second ? most : 0.f;
                if (!ra.empty() && ra.back()[1] != v) ra.push_back({c.on_keys[i].first, ra.back()[1]});
                ra.push_back({c.on_keys[i].first, v});
            }
        }
        if (!c.seen.empty()) { // not drawn: nothing new from it either (what flies is gone within its short life)
            std::vector<std::array<f32, 2>> on;
            const std::vector<std::array<f32, 2>> was = ra.empty() ? std::vector<std::array<f32, 2>>{{0.f, rate}} : ra;
            if (c.seen.size() == 1) on.push_back({0.f, 0.f});
            else for (const auto &x : c.seen) {
                if (!on.empty()) on.push_back({x.first, on.back()[1]});
                on.push_back({x.first, x.second ? was[0][1] : 0.f});
            }
            ra = on;
        }
        auto dr = drives_of(c);
        dr.erase(std::remove_if(dr.begin(), dr.end(), [&](const auto &x) { return !driven.count(x.what); }), dr.end());
        for (const auto &k : al) light |= std::fabs(k[1] - rest) > 0.01f;
        for (const auto &k : ra) births |= std::fabs(k[1] - rate) > 0.01f;
        NifShaderAnim whole; // (nothing of the emitter's own in it: the sequence's)
        whole.flags = (u16)(c.seq_cycle << 1), whole.frequency = c.seq_frequency, whole.start = c.seq_start, whole.stop = c.seq_stop;
        const NifShaderAnim &time = !c.alpha.interp_type.empty() ? c.alpha : !c.rate.interp_type.empty() ? c.rate : !c.speed.interp_type.empty() ? c.speed
                                  : !c.radius.interp_type.empty() ? c.radius : !c.life.interp_type.empty() ? c.life : !c.pull.empty() ? c.pull.begin()->second : whole;
        if (!al.empty() || !ra.empty() || !dr.empty()) put((u32)osk_path_key(c.name.c_str()), time, al, ra, dr);
    }
    std::vector<std::array<f32, 2>> own;
    keys(ps.own_alpha, 16, own);
    for (const auto &k : own) light |= std::fabs(k[1] - rest) > 0.01f;
    if (!light && !births && driven.empty()) { // nothing of it can be told from the model at rest
        out.clips.clear();
        return;
    }
    if (!births) // the same as its own
        for (auto &c : out.clips) c.keys.resize(c.c.alpha_count), c.c.rate_count = 0;
    if (!light)
        for (auto &c : out.clips) c.keys.erase(c.keys.begin(), c.keys.begin() + c.c.alpha_count), c.c.alpha_count = 0;
    out.clips.erase(std::remove_if(out.clips.begin(), out.clips.end(), [](const PsysEmitterOut::Clip &c) { return c.keys.empty() && c.drives.empty(); }), out.clips.end());
    std::vector<PsysEmitterOut::Clip::Drive> by_itself;
    if (itself.any)
        for (auto &d : drives_of(itself.c)) if (driven.count(d.what)) by_itself.push_back(std::move(d));
    if (light) {
        put(OSK_PSYS_CLIP_REST, NifShaderAnim(), {{0.f, rest}}, {});
        if (own.empty()) own.push_back({0.f, rest});
        if (itself.any && !itself.alpha.empty()) put(OSK_PSYS_CLIP_OWN, itself.t, itself.alpha, {}, by_itself);
        else put(OSK_PSYS_CLIP_OWN, by_itself.empty() ? ps.own_alpha : itself.t, own, {}, by_itself);
        out.mat.alpha = 1.f;
    } else if (!by_itself.empty()) put(OSK_PSYS_CLIP_OWN, itself.t, {}, {}, by_itself);
    std::sort(out.clips.begin(), out.clips.end(), [](const PsysEmitterOut::Clip &a, const PsysEmitterOut::Clip &b) { return a.c.name < b.c.name; });
}

bool psys_convert(const NifParticleSystem &ps, const f32 place[12], bool addon, PsysEmitterOut &out, std::string &why,
                  PsysBuildStats &st) {
    st.systems++;
    out = PsysEmitterOut();
    OskPsysEmitter &e = out.e;
    auto skip = [&](const std::string &w) {
        why = w;
        st.skipped[w]++;
        return false;
    };
    if (ps.emitter_type.empty()) return skip("no active emitter");
    if (!ps.has_shader || ps.mat.kind != NifMaterial::EFFECT) return skip("no BSEffectShaderProperty");
    // ---- birth rate / visibility ----
    f32 rate = 0;
    std::vector<OskMatAnimKey> keys;
    if (ps.has_birth) {
        bool resampled = false, raised = false;
        if (ps.birth.key_count && sample_shader_anim(ps.birth, false, 0.05f, OSK_PSYS_MAX_BIRTH_KEYS, keys, &resampled, &raised)) {
            for (const auto &k : keys) rate = std::max(rate, k.value[0]);
            if (keys.size() <= 1) {
                rate = keys.empty() ? 0.f : keys[0].value[0];
                keys.clear();
            }
        } else if (ps.birth.value[0] > -1e30f && std::isfinite(ps.birth.value[0])) {
            rate = ps.birth.value[0];
        }
    }
    if (!(rate > 0.f)) return skip("birth rate 0 (no emitter controller / zero keys)");
    if (ps.vis_keys.empty() && ps.vis_value == 0) return skip("emitter visibility off");
    // ---- material ----
    {
        MeshOptions mo;
        MeshStats ms;
        std::vector<std::string> tex;
        out.mat = build_material(ps.mat, true, false, mo, tex, ms);
        out.mat.flags |= OSK_MAT_VERTEX_COLOR | OSK_MAT_VERTEX_ALPHA | OSK_MAT_TWO_SIDED | OSK_MAT_NO_ZWRITE;
        out.mat.flags &= ~(u32)OSK_MAT_DECAL;
        if (ps.block_type != "BSStripParticleSystem") { /* billboards face the camera: no view falloff. A ribbon is seen only where it does */
            out.mat.flags &= ~(u32)OSK_MAT_EFFECT_FALLOFF;
            std::memset(out.mat.specular, 0, sizeof out.mat.specular);
        }
        if (!(out.mat.flags & (OSK_MAT_ALPHA_BLEND | OSK_MAT_ALPHA_TEST))) {
            out.mat.flags |= OSK_MAT_ALPHA_BLEND;  // no NiAlphaProperty: Skyrim still blends particles [INF]
            out.mat.blend_src = 6;
            out.mat.blend_dst = 7;
            out.notes.push_back("no NiAlphaProperty: alpha blend assumed");
        }
        if (!out.mat.diffuse_key) return skip("effect shader without a source texture");
        for (auto &t : tex)
            if (std::find(out.textures.begin(), out.textures.end(), t) == out.textures.end()) out.textures.push_back(t);
    }
    // ---- frames ----
    f32 ew[12];
    m34_mul(place, ps.emitter_world, ew);
    std::memcpy(e.xform, ew, sizeof e.xform);
    const f32 sys_scale = m34_scale(ps.world) * m34_scale(place);  // particle sizes / speeds live in system space
    // ---- emitter ----
    const std::string &et = ps.emitter_type;
    st.emitters[et]++;
    if (et == "NiPSysBoxEmitter") e.shape = OSK_PSYS_SHAPE_BOX;
    else if (et == "NiPSysSphereEmitter") e.shape = OSK_PSYS_SHAPE_SPHERE;
    else if (et == "NiPSysCylinderEmitter") e.shape = OSK_PSYS_SHAPE_CYLINDER;
    else if (et == "NiPSysMeshEmitter") e.shape = ps.mesh_points.empty() ? OSK_PSYS_SHAPE_POINT : OSK_PSYS_SHAPE_MESH;
    for (int k = 0; k < 3; k++) e.dims[k] = ps.dims[k];
    if (e.shape == OSK_PSYS_SHAPE_MESH) {
        // at most 64 points, evenly picked; mesh emitters keep their points in mesh space (xform = identity)
        const size_t n = ps.mesh_points.size() / 3, take = std::min<size_t>(n, 64);
        for (size_t i = 0; i < take; i++) {
            size_t j = take == n ? i : (i * n) / take;
            f32 p[3];
            m34_point(place, &ps.mesh_points[j * 3], p);
            f32 w = 0.f;
            if (ps.mesh_velocity_type == 0 && ps.mesh_normals.size() == ps.mesh_points.size()) {
                f32 nn[3];
                m34_dir(place, &ps.mesh_normals[j * 3], nn);
                const f32 l = len3(nn);
                s8 b[4] = {0, 0, 127, 0};
                if (l > 1e-6f) for (int k = 0; k < 3; k++) b[k] = (s8)std::lround(nn[k] / l * 127.f);
                std::memcpy(&w, b, 4);
                e.flags |= OSK_PSYS_F_NORMALS;
            }
            out.points.insert(out.points.end(), {p[0], p[1], p[2], w});
        }
        std::memcpy(e.xform, place, sizeof e.xform);  // points are placed already; the frame only orients velocity
        if (ps.mesh_velocity_type == 2) {
            // NI_VELOCITY_USE_DIRECTION: the particles leave along the emitter's Emission Axis (declination spreads them
            // about it), not along the frame's Z (issue #4: the dragon breath's flame array rose as a cloud). The frame's
            // Z becomes the axis.
            f32 a[3];
            m34_dir(place, ps.mesh_axis, a);
            const f32 l = len3(a);
            if (l > 1e-6f) {
                for (f32 &v : a) v /= l;
                f32 h[3] = {0.f, 0.f, 1.f};
                if (std::fabs(a[2]) > 0.9f) h[0] = 1.f, h[2] = 0.f;
                f32 x[3] = {h[1] * a[2] - h[2] * a[1], h[2] * a[0] - h[0] * a[2], h[0] * a[1] - h[1] * a[0]};
                const f32 lx = len3(x);
                for (f32 &v : x) v /= lx;
                const f32 y[3] = {a[1] * x[2] - a[2] * x[1], a[2] * x[0] - a[0] * x[2], a[0] * x[1] - a[1] * x[0]};
                for (int r = 0; r < 3; r++) e.xform[r * 4 + 0] = x[r], e.xform[r * 4 + 1] = y[r], e.xform[r * 4 + 2] = a[r];
            }
            char buf[96];
            std::snprintf(buf, sizeof buf, "mesh emitter: along its emission axis (%.2f %.2f %.2f)", (double)ps.mesh_axis[0],
                          (double)ps.mesh_axis[1], (double)ps.mesh_axis[2]);
            out.notes.push_back(buf);
        }
        e.point_count = (u32)take;
        if (ps.mesh_velocity_type != 2 && !(e.flags & OSK_PSYS_F_NORMALS)) out.notes.push_back("mesh emitter: velocity from declination (normals not kept)");
    }
    e.speed = ps.speed * sys_scale;
    e.speed_var = ps.speed_var * sys_scale;
    e.decl = ps.decl;
    e.decl_var = ps.decl_var;
    e.planar = ps.planar;
    e.planar_var = ps.planar_var;
    e.radius = ps.radius * sys_scale;
    e.radius_var = ps.radius_var * sys_scale;
    e.life = ps.life;
    e.life_var = ps.life_var;
    if (!(e.life > 0.f)) return skip("life span 0");
    if (!(e.radius > 0.f)) return skip("particle radius 0");
    // ---- birth keys ----
    e.birth_rate = rate;
    e.birth_cycle = (u8)ps.birth.cycle();
    e.birth_freq = ps.birth.frequency > 0.f ? ps.birth.frequency : 1.f;
    e.birth_start = ps.birth.start;
    e.birth_stop = ps.birth.stop;
    if (!keys.empty()) {
        e.birth_key_count = (u8)keys.size();
        for (size_t i = 0; i < keys.size(); i++) {
            e.birth_keys[i][0] = keys[i].time;
            e.birth_keys[i][1] = std::max(0.f, keys[i].value[0]);
        }
        st.birth_keyed++;
        if (e.birth_cycle == 2) {
            e.flags |= OSK_PSYS_F_BURST;
            st.burst++;
        }
    }
    if (!ps.vis_keys.empty()) {
        size_t n = std::min<size_t>(ps.vis_keys.size(), 4);
        e.vis_key_count = (u8)n;
        for (size_t i = 0; i < n; i++) {
            e.vis_keys[i][0] = ps.vis_keys[i].first;
            e.vis_keys[i][1] = ps.vis_keys[i].second ? 1.f : 0.f;
        }
        bool any_on = false;
        for (auto &k : ps.vis_keys) any_on |= k.second != 0;
        if (!any_on) return skip("emitter visibility keys never on");
        bool all_on = true;
        for (size_t i = 0; i < n; i++) all_on &= e.vis_keys[i][1] > 0.5f;
        if (!all_on) {
            e.flags |= OSK_PSYS_F_VIS_KEYS;
            st.vis_keyed++;
        } else {
            e.vis_key_count = 0;
        }
        if (ps.vis_keys.size() > 4) out.notes.push_back("more than 4 visibility keys: first 4 kept");
    }
    // ---- colour ----
    for (int k = 0; k < 4; k++) e.color0[k] = ps.init_color[k];
    if (ps.simple_color) {
        e.flags |= OSK_PSYS_F_SIMPLE_COLOR;
        e.fade_in = ps.fade_in;
        e.fade_out = ps.fade_out;
        for (int k = 0; k < 4; k++) e.color_t[k] = ps.color_t[k];
        // monotone breakpoints (the runtime lerps between consecutive ones)
        for (int k = 1; k < 4; k++) e.color_t[k] = std::max(e.color_t[k], e.color_t[k - 1]);
        std::memcpy(e.colors, ps.colors, sizeof e.colors);
    }
    // ---- size over life ----
    if (!ps.scales.empty()) {
        const size_t n = ps.scales.size();
        if (n <= OSK_PSYS_MAX_SCALES) {
            for (size_t i = 0; i < n; i++) e.scale[i] = ps.scales[i];
            e.scale_count = (u32)n;
        } else {
            for (u32 i = 0; i < OSK_PSYS_MAX_SCALES; i++) {  // resample at uniform t
                f32 t = (f32)i / (OSK_PSYS_MAX_SCALES - 1) * (f32)(n - 1);
                size_t a = (size_t)t, b = std::min(a + 1, n - 1);
                f32 f = t - (f32)a;
                e.scale[i] = ps.scales[a] + (ps.scales[b] - ps.scales[a]) * f;
            }
            e.scale_count = OSK_PSYS_MAX_SCALES;
        }
    }
    // ---- rotation ----
    if (ps.rotation) {
        e.flags |= OSK_PSYS_F_ROTATION;
        if (ps.rot_random_sign) e.flags |= OSK_PSYS_F_ROT_RANDOM_SIGN;
        e.rot_angle = ps.rot_angle;
        e.rot_angle_var = ps.rot_angle_var;
        e.rot_speed = ps.rot_speed;
        e.rot_speed_var = ps.rot_speed_var;
    }
    // ---- forces ----
    std::map<std::string, Led> force_of; // by modifier
    // whether some clip has it work otherwise than it does at rest (the last moments of one don't count: nothing is left)
    std::vector<std::array<f32, 2>> shines; // its shader's own strength over time
    if (std::vector<OskMatAnimKey> k; !ps.own.empty() && !ps.own_alpha.interp_type.empty() && sample_shader_anim(ps.own_alpha, false, 0.02f, 16, k, nullptr, nullptr) && k.size() > 1)
        for (const OskMatAnimKey &x : k) shines.push_back({x.time, x.value[0]});
    const OwnTime itself = psys_own(ps, shines);
    auto switched = [&](const std::string &name, bool rest) {
        if (const auto w = itself.c.works.find(name); w != itself.c.works.end())
            for (const auto &x : w->second) if ((x.second != 0) != rest) return true;
        for (const auto &c : ps.clips)
            if (const auto w = c.works.find(name); w != c.works.end())
                for (const auto &x : w->second)
                    if ((x.second != 0) != rest && x.first <= c.seq_start + 0.8f * (c.seq_stop - c.seq_start)) return true;
        return false;
    };
    auto varies = [&](const std::string &name) {
        if (itself.c.pull.count(name)) return true;
        for (const auto &c : ps.clips) {
            const auto g = c.pull.find(name);
            if (g == c.pull.end()) continue;
            const f32 own = g->second.key_count ? g->second.keys[1] : g->second.value[0];
            for (const auto &o : ps.clips)
                if (const auto x = o.pull.find(name); x != o.pull.end()) {
                    const NifShaderAnim &a = x->second;
                    for (u32 k = 0; k < std::max(1u, a.key_count); k++)
                        if (std::fabs((a.key_count ? a.keys[k * a.key_floats() + 1] : a.value[0]) - own) > 0.01f * std::fabs(own) + 0.01f) return true;
                }
        }
        return false;
    };
    bool any_world = false, any_local = false;
    f32 reach = 0.f; // the forces' strengths together
    for (const auto &g : ps.gravity) {
        if (getenv("OSK_PSYS_GRAV_DEBUG"))
            out.notes.push_back("gravity force " + std::to_string(g.force) + " decay " + std::to_string(g.decay) + " strength " +
                                std::to_string(g.strength) + " axis " + std::to_string(g.axis[0]) + "," + std::to_string(g.axis[1]) +
                                "," + std::to_string(g.axis[2]) + " world " + std::to_string(g.world_aligned) + " turb " +
                                std::to_string(g.turbulence) + " x" + std::to_string(g.turbulence_scale) + " active " +
                                std::to_string(g.active));
        const bool turns = switched(g.name, g.active);
        if (!g.active && !turns) continue;
        OskPsysForce f{};
        m34_point(place, g.pos, f.center);
        if (g.world_aligned) std::memcpy(f.axis, g.axis, sizeof f.axis);
        else m34_dir(place, g.axis, f.axis);
        const f32 l = len3(f.axis);
        if (l > 1e-6f)
            for (f32 &v : f.axis) v /= l;
        f.strength = g.strength * sys_scale * (g.bomb ? 1.f : 1.6f);
        f.decay = g.decay;
        if (g.bomb) {
            f.kind = (u8)(g.symmetry == 1 ? OSK_PSYS_BOMB_AXIS : g.symmetry == 2 ? OSK_PSYS_BOMB_PLANE : OSK_PSYS_BOMB_POINT);
            f.fade = (u8)(g.decay_type <= 2 ? g.decay_type : 0);
            if (f.fade && !(g.decay > 0.f)) continue; // its range is nothing
        } else {
            f.kind = g.force == 1 ? OSK_PSYS_GRAVITY_POINT : OSK_PSYS_GRAVITY;
            e.turbulence += 500.f * g.turbulence * g.turbulence_scale * sys_scale;
        }
        const bool led = !g.world_aligned && (turns || (!g.bomb && varies(g.name)));
        if (led) force_of[g.name] = {(u32)out.forces.size(), f.strength};
        if (!g.active) f.strength = 0.f;
        if (!led && !g.bomb && g.force != 1 && !(g.decay != 0.f)) {
            for (int k = 0; k < 3; k++) e.gravity[k] += f.axis[k] * f.strength;
            (g.world_aligned ? any_world : any_local) = true;
        } else if (f.strength != 0.f || led) {
            out.forces.push_back(f);
            reach += std::fabs(f.strength);
        }
    }
    if (any_world && !any_local) e.flags |= OSK_PSYS_F_GRAVITY_WORLD;
    if (any_world && any_local) out.notes.push_back("mixed world-aligned and local gravity: treated as local");
    f32 slow[6] = {0, 0, 0, 0, 0, 0}, least = 0.f; // xx yy zz xy xz yz
    bool everywhere = true;
    const size_t drag_first = out.forces.size();
    for (const auto &g : ps.drags) {
        const bool turns = switched(g.name, g.active);
        if (!g.active && !turns) continue;
        OskPsysForce f{};
        f.kind = OSK_PSYS_DRAG;
        m34_point(place, g.pos, f.center);
        m34_dir(place, g.axis, f.axis);
        const f32 l = len3(f.axis);
        if (!(l > 1e-6f) || !(g.pct > 0.f)) continue;
        for (f32 &v : f.axis) v /= l;
        f.strength = std::min(g.pct, 1.f), f.decay = g.range, f.falloff = g.falloff;
        everywhere &= g.range > 1e5f && !turns;
        if (turns) force_of[g.name] = {(u32)out.forces.size(), f.strength};
        for (int k = 0; k < 3; k++) slow[k] += f.strength * f.axis[k] * f.axis[k];
        slow[3] += f.strength * f.axis[0] * f.axis[1], slow[4] += f.strength * f.axis[0] * f.axis[2], slow[5] += f.strength * f.axis[1] * f.axis[2];
        out.forces.push_back(f);
        if (!g.active) out.forces.back().strength = 0.f;
    }
    least = std::min(slow[0], std::min(slow[1], slow[2]));
    if (everywhere && std::max(slow[0], std::max(slow[1], slow[2])) - least < 0.01f * least && std::fabs(slow[3]) + std::fabs(slow[4]) + std::fabs(slow[5]) < 0.01f * least) {
        out.forces.resize(drag_first); // alike every way
        e.drag = std::min(least, 1.f);
    }
    // ---- sub-textures ----
    if (!ps.subtex.empty()) {
        for (const auto &r : ps.subtex) out.uvs.push_back({unorm16(r[0]), unorm16(r[1]), unorm16(r[2]), unorm16(r[3])});
        e.uv_count = (u16)std::min<size_t>(out.uvs.size(), 0xFFFF);
        if (ps.subtex_mod) {
            e.flags |= OSK_PSYS_F_SUBTEX;
            e.subtex[0] = ps.subtex_params[0];
            e.subtex[1] = ps.subtex_params[1];
            e.subtex[2] = ps.subtex_params[2];
            e.subtex[3] = ps.subtex_params[5];
            st.subtex++;
            if (ps.subtex_params[3] >= ps.subtex_params[2] && ps.subtex_params[2] > 0.f) e.flags |= OSK_PSYS_F_HOLD_LAST;
            e.subtex[3] += 0.5f * ps.subtex_params[6]; // (each has its own number of frames: the middle)
        }
    }
    if (ps.lod) {
        e.flags |= OSK_PSYS_F_LOD;
        for (int k = 0; k < 4; k++) e.lod[k] = ps.lod_params[k];
    }
    if (ps.world_space) e.flags |= OSK_PSYS_F_WORLD_SPACE;
    if (ps.block_type == "BSStripParticleSystem") {
        e.flags |= OSK_PSYS_F_STRIP;
        OskPsysForce f{};
        f.kind = OSK_PSYS_TRAIL;
        f.points = ps.strip_points;
        out.forces.push_back(f);
    }
    if (ps.upright) {
        OskPsysForce f{};
        f.kind = OSK_PSYS_UPRIGHT;
        for (int k = 0; k < 3; k++) f.center[k] = ps.up_at[k], f.axis[k] = ps.up_axis[k];
        f.strength = ps.up_front[0], f.decay = ps.up_front[1], f.falloff = ps.up_front[2];
        out.forces.push_back(f);
    }
    if (ps.ball.number >= 0) {
        const auto &b = ps.ball;
        OskPsysForce f{};
        f.kind = OSK_PSYS_BALL, f.fade = (u8)std::min(b.number, 255);
        for (int k = 0; k < 3; k++) f.center[k] = b.at[k];
        f.axis[0] = b.friction, f.axis[1] = b.lin_damp, f.axis[2] = b.ang_damp;
        f.strength = b.radius, f.decay = b.mass, f.falloff = b.restitution;
        out.forces.push_back(f);
    }
    psys_clips(ps, rate, sys_scale, force_of, place, itself, out);
    if (addon) {
        e.flags |= OSK_PSYS_F_ADDON;
        st.addon++;
    }
    // ---- capacity ----
    const f32 life_max = e.life + 0.5f * std::fabs(e.life_var);
    const f32 est = rate * life_max * 1.25f + 1.f;
    e.max_particles = ps.max_particles ? ps.max_particles : (u16)std::min(4096.f, est);
    if (!ps.max_particles) out.notes.push_back("no NiPSysData: capacity from birth rate x life");
    // ---- bounds (conservative): emitter volume + travel + particle size ----
    {
        f32 smax = 1.f;
        for (u32 i = 0; i < e.scale_count; i++) smax = std::max(smax, e.scale[i]);
        const f32 size = (e.radius + std::fabs(e.radius_var)) * smax;
        const f32 vmax = std::fabs(e.speed) + 0.5f * std::fabs(e.speed_var);
        const f32 g = len3(e.gravity) + reach + e.turbulence * 0.1f; // (turbulence comes and goes)
        // displacement under a constant acceleration a with the runtime drag v *= (1 - drag)^(30 dt) (osk/particles.h):
        // x(T) = v0 (1 - e^-kT) / k + a (T - (1 - e^-kT) / k) / k, k = -30 ln(1 - drag); k = 0: v0 T + a T^2 / 2
        const f32 kd = least > 0.f && everywhere ? -30.f * std::log(std::max(0.01f, 1.f - std::min(least, 0.99f))) : 0.f;
        auto disp = [&](f32 v0, f32 a, f32 T) {
            if (kd < 1e-4f) return v0 * T + 0.5f * a * T * T;
            const f32 f = (1.f - std::exp(-kd * T)) / kd;
            return v0 * f + a * (T - f) / kd;
        };
        const f32 travel = disp(vmax, g, life_max);
        f32 ext = 0;
        if (e.shape == OSK_PSYS_SHAPE_BOX) ext = 0.5f * len3(e.dims);
        else if (e.shape == OSK_PSYS_SHAPE_SPHERE) ext = e.dims[0];
        else if (e.shape == OSK_PSYS_SHAPE_CYLINDER) ext = std::sqrt(e.dims[0] * e.dims[0] + 0.25f * e.dims[1] * e.dims[1]);
        ext *= m34_scale(e.xform);
        f32 c[3] = {e.xform[3], e.xform[7], e.xform[11]};
        if (e.shape == OSK_PSYS_SHAPE_MESH && !out.points.empty()) {
            f32 mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f};
            for (size_t i = 0; i + 3 < out.points.size(); i += 4)
                for (int k = 0; k < 3; k++) { mn[k] = std::min(mn[k], out.points[i + k]); mx[k] = std::max(mx[k], out.points[i + k]); }
            for (int k = 0; k < 3; k++) c[k] = 0.5f * (mn[k] + mx[k]);
            f32 d[3] = {mx[0] - mn[0], mx[1] - mn[1], mx[2] - mn[2]};
            ext = 0.5f * len3(d);
        }
        // mean drift along the emission axis + gravity, half of it moves the centre
        f32 axis[3] = {0, 0, 1}, ax[3];
        m34_dir(e.xform, axis, ax);
        f32 al = len3(ax);
        f32 drift[3];
        for (int k = 0; k < 3; k++)
            drift[k] = disp((al > 1e-6f ? ax[k] / al : axis[k]) * e.speed * std::cos(std::min(3.14159f, std::fabs(e.decl))),
                            e.gravity[k], e.life);
        for (int k = 0; k < 3; k++) e.sphere[k] = c[k] + 0.5f * drift[k];
        e.sphere[3] = ext + 0.5f * len3(drift) + travel + size;
    }
    if (!finite_all(e.xform, 12) || !finite_all(e.sphere, 4) || !finite_all(e.gravity, 3))
        return skip("non-finite emitter values");
    for (auto &m : ps.modifiers) st.modifiers[m]++;
    for (const auto &o : ps.own) {
        const auto w = itself.c.works.find(o.whose);
        if (!o.works || o.kind == "NiPSysGravityModifier" || o.kind == "NiPSysBombModifier" || o.kind == "NiPSysDragModifier" || w == itself.c.works.end() || w->second.size() < 2) continue;
        st.unhandled["NiPSysModifierActiveCtlr of " + o.kind]++;
        out.notes.push_back("not converted: NiPSysModifierActiveCtlr of " + o.kind);
    }
    for (auto &u : ps.unhandled) {
        st.unhandled[u]++;
        out.notes.push_back("not converted: " + u);
    }
    for (auto &w : ps.warnings) out.notes.push_back("warning: " + w);
    if (ps.animated) out.notes.push_back("animated ancestor: emitter drawn at its rest transform");
    st.converted++;
    return true;
}

std::string psys_describe(const OskPsysEmitter &e, const OskMaterial &m) {
    static const char *shapes[] = {"point", "box", "sphere", "cyl", "mesh"};
    char b[1024];
    std::snprintf(b, sizeof b,
                  "%s dims %.1f %.1f %.1f at %.1f %.1f %.1f | rate %.1f%s life %.2f+-%.2f speed %.1f+-%.1f decl %.2f+-%.2f "
                  "| r %.1f+-%.1f scales %u [%.2f..%.2f] | max %u | grav %.1f %.1f %.1f sph %.1f turb %.1f drag %.2f | "
                  "rot %s %.2f/%.2f | col %s fade %.2f/%.2f c0 %.2f %.2f %.2f %.2f c1 %.2f %.2f %.2f %.2f c2 %.2f %.2f %.2f %.2f | "
                  "uv %u%s | blend %u/%u flags %08X emit %.2f %.2f %.2f x%.2f | sphere r %.0f",
                  shapes[e.shape < 5 ? e.shape : 0], e.dims[0], e.dims[1], e.dims[2], e.xform[3], e.xform[7], e.xform[11],
                  e.birth_rate, e.birth_key_count ? " (keyed)" : "", e.life, e.life_var, e.speed, e.speed_var, e.decl,
                  e.decl_var, e.radius, e.radius_var, e.scale_count, e.scale_count ? e.scale[0] : 1.f,
                  e.scale_count ? e.scale[e.scale_count - 1] : 1.f, e.max_particles, e.gravity[0], e.gravity[1],
                  e.gravity[2], e.gravity_sph, e.turbulence, e.drag, (e.flags & OSK_PSYS_F_ROTATION) ? "on" : "off",
                  e.rot_speed, e.rot_speed_var, (e.flags & OSK_PSYS_F_SIMPLE_COLOR) ? "simple" : "init", e.fade_in,
                  e.fade_out, e.colors[0][0], e.colors[0][1], e.colors[0][2], e.colors[0][3], e.colors[1][0], e.colors[1][1],
                  e.colors[1][2], e.colors[1][3], e.colors[2][0], e.colors[2][1], e.colors[2][2], e.colors[2][3],
                  e.uv_count, (e.flags & OSK_PSYS_F_SUBTEX) ? " flipbook" : "", m.blend_src, m.blend_dst, m.flags,
                  m.emissive[0], m.emissive[1], m.emissive[2], m.emissive[3], e.sphere[3]);
    return b;
}

std::string validate_osps(const u8 *p, size_t n) {
    if (n < sizeof(OskPsysHeader)) return "short payload";
    OskPsysHeader h;
    std::memcpy(&h, p, sizeof h);
    if (h.magic != OSK_PSYS_MAGIC || h.version != OSK_PSYS_VERSION) return "bad magic / version";
    auto sec = [&](u32 off, u32 count, size_t sz) { return (off & 15u) == 0 && (u64)off + (u64)count * sz <= n; };
    if (!sec(h.set_offset, h.set_count, sizeof(OskPsysSet)) || !sec(h.base_offset, h.base_count, sizeof(OskPsysBase)) ||
        !sec(h.emitter_offset, h.emitter_count, sizeof(OskPsysEmitter)) ||
        !sec(h.material_offset, h.material_count, sizeof(OskMaterial)) || !sec(h.point_offset, h.point_count, 16) ||
        !sec(h.uv_offset, h.uv_count, 8))
        return "section out of range / misaligned";
    const OskPsysSet *sets = (const OskPsysSet *)(p + h.set_offset);
    for (u32 i = 0; i < h.set_count; i++) {
        if (i && sets[i].mesh_key <= sets[i - 1].mesh_key) return "sets not sorted";
        if ((u64)sets[i].emitter_first + sets[i].emitter_count > h.emitter_count || !sets[i].emitter_count)
            return "set emitter range";
    }
    const OskPsysBase *bases = (const OskPsysBase *)(p + h.base_offset);
    for (u32 i = 0; i < h.base_count; i++) {
        if (i && bases[i].form_id <= bases[i - 1].form_id) return "bases not sorted";
        if (bases[i].set_index >= h.set_count) return "base set index";
    }
    const OskPsysEmitter *em = (const OskPsysEmitter *)(p + h.emitter_offset);
    for (u32 i = 0; i < h.emitter_count; i++) {
        if (em[i].material >= h.material_count) return "emitter material index";
        if ((u64)em[i].point_first + em[i].point_count > h.point_count) return "emitter point range";
        if ((u64)em[i].uv_first + em[i].uv_count > h.uv_count) return "emitter uv range";
        if (em[i].shape > OSK_PSYS_SHAPE_MESH || em[i].birth_key_count > OSK_PSYS_MAX_BIRTH_KEYS ||
            em[i].vis_key_count > 4 || em[i].scale_count > OSK_PSYS_MAX_SCALES)
            return "emitter field range";
        if (!(em[i].life > 0.f) || !(em[i].birth_rate > 0.f)) return "emitter life / rate";
    }
    if (h.more_offset) {
        if (!sec(h.more_offset, 1, sizeof(OskPsysMore))) return "more: out of range";
        OskPsysMore m;
        std::memcpy(&m, p + h.more_offset, sizeof m);
        if (!sec(m.force_offset, m.force_count, sizeof(OskPsysForce)) || !sec(m.clip_offset, m.clip_count, sizeof(OskPsysClip)) || !sec(m.key_offset, m.key_count, 8))
            return "more: section out of range / misaligned";
        const OskPsysForce *f = (const OskPsysForce *)(p + m.force_offset);
        for (u32 i = 0; i < m.force_count; i++)
            if (f[i].emitter >= h.emitter_count || (i && f[i].emitter < f[i - 1].emitter) || !f[i].kind || f[i].kind > OSK_PSYS_BALL) return "force";
        const OskPsysClip *c = (const OskPsysClip *)(p + m.clip_offset);
        for (u32 i = 0; i < m.clip_count; i++)
            if (c[i].emitter >= h.emitter_count || (i && c[i].emitter < c[i - 1].emitter) || (u64)c[i].key_first + c[i].alpha_count + c[i].rate_count > m.key_count) return "clip";
        const OskPsysDrive *d = (const OskPsysDrive *)(p + m.drive_offset);
        if (m.drive_count && !sec(m.drive_offset, m.drive_count, sizeof(OskPsysDrive))) return "drives: out of range / misaligned";
        for (u32 i = 0; i < m.drive_count; i++)
            if (d[i].emitter >= h.emitter_count || (i && d[i].emitter < d[i - 1].emitter) || !d[i].key_count || (u64)d[i].key_first + d[i].key_count > m.key_count) return "drive";
    }
    return "";
}

}  // namespace oska
