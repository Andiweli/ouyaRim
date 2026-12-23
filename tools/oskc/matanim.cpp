#include "matanim.h"

#include "util.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace oska {

bool MatAnimTrack::operator==(const MatAnimTrack &o) const {
    OskMatAnimTrack a = t, b = o.t;
    a.key_first = b.key_first = 0;
    if (std::memcmp(&a, &b, sizeof a)) return false;
    if (keys.size() != o.keys.size()) return false;
    return keys.empty() || !std::memcmp(keys.data(), o.keys.data(), keys.size() * sizeof keys[0]);
}

void MatAnimStats::add(const MatAnimStats &o) {
    controllers += o.controllers;
    tracks += o.tracks;
    keys += o.keys;
    resampled += o.resampled;
    tolerance_raised += o.tolerance_raised;
    dropped += o.dropped;
    for (auto &kv : o.dropped_why) dropped_why[kv.first] += kv.second;
    for (auto &kv : o.targets) targets[kv.first] += kv.second;
}

const char *matanim_target_name(u32 t) {
    static const char *const k[OSK_MATANIM_TARGET_COUNT] = {
        "uv_offset_u", "uv_offset_v", "uv_scale_u",          "uv_scale_v",           "emissive_mult",
        "alpha",       "emissive_color", "falloff_start",    "falloff_stop",         "falloff_start_opacity",
        "falloff_stop_opacity", "specular_color", "specular_strength", "glossiness", "alpha_test_ref"};
    return t < OSK_MATANIM_TARGET_COUNT ? k[t] : "?";
}

// nif.xml EffectShaderControlledVariable / EffectShaderControlledColor / LightingShaderControlledVariable /
// LightingShaderControlledColor.
int matanim_target(const NifShaderAnim &a) {
    switch (a.source) {
    case NifShaderAnim::EFFECT_FLOAT:
        switch (a.variable) {
        case 0: return OSK_MATANIM_EMISSIVE_MULT;
        case 1: return OSK_MATANIM_FALLOFF_START;   // degrees in the controller, cosine in OskMaterial
        case 2: return OSK_MATANIM_FALLOFF_STOP;
        case 3: return OSK_MATANIM_FALLOFF_START_OPACITY;
        case 4: return OSK_MATANIM_FALLOFF_STOP_OPACITY;
        case 5: return OSK_MATANIM_ALPHA;
        case 6: return OSK_MATANIM_UV_OFFSET_U;
        case 7: return OSK_MATANIM_UV_SCALE_U;
        case 8: return OSK_MATANIM_UV_OFFSET_V;
        case 9: return OSK_MATANIM_UV_SCALE_V;
        }
        return -1;
    case NifShaderAnim::EFFECT_COLOR: return a.variable == 0 ? OSK_MATANIM_EMISSIVE_COLOR : -1;
    case NifShaderAnim::LIGHTING_FLOAT:
        switch (a.variable) {
        case 9: return OSK_MATANIM_GLOSSINESS;
        case 10: return OSK_MATANIM_SPECULAR_STRENGTH;
        case 11: return OSK_MATANIM_EMISSIVE_MULT;
        case 12: return OSK_MATANIM_ALPHA;
        case 20: return OSK_MATANIM_UV_OFFSET_U;
        case 21: return OSK_MATANIM_UV_SCALE_U;
        case 22: return OSK_MATANIM_UV_OFFSET_V;
        case 23: return OSK_MATANIM_UV_SCALE_V;
        }
        return -1;  // 0 refraction strength, 8 environment map scale: no runtime consumer
    case NifShaderAnim::LIGHTING_COLOR:
        return a.variable == 0 ? OSK_MATANIM_SPECULAR_COLOR : a.variable == 1 ? OSK_MATANIM_EMISSIVE_COLOR : -1;
    case NifShaderAnim::ALPHA_TEST_REF: return OSK_MATANIM_ALPHA_TEST_REF;
    }
    return -1;
}

namespace {

struct Curve {
    const NifShaderAnim &a;
    u32 kf, n, nc;
    f32 time(u32 i) const { return a.keys[(size_t)i * kf]; }
    f32 val(u32 i, u32 c) const { return a.keys[(size_t)i * kf + 1 + c]; }
    // quadratic keys: nif.xml "Forward" then "Backward"; the first is the tangent INTO the key, the second the tangent
    // OUT of it (a linear scroll authored as Bezier stores in = out = segment delta, which this reading keeps linear).
    f32 tin(u32 i, u32 c) const { return a.keys[(size_t)i * kf + 1 + nc + c]; }
    f32 tout(u32 i, u32 c) const { return a.keys[(size_t)i * kf + 1 + 2 * nc + c]; }
    // TBC (Kochanek-Bartels): incoming / outgoing tangent at key i from its neighbours (one-sided at the ends).
    void kb(u32 i, u32 c, f32 &in, f32 &out) const {
        f32 T = a.keys[(size_t)i * kf + 1 + nc], B = a.keys[(size_t)i * kf + 2 + nc], C = a.keys[(size_t)i * kf + 3 + nc];
        f32 dp = i > 0 ? val(i, c) - val(i - 1, c) : (i + 1 < n ? val(i + 1, c) - val(i, c) : 0.f);
        f32 dn = i + 1 < n ? val(i + 1, c) - val(i, c) : dp;
        in = 0.5f * (1 - T) * ((1 - C) * (1 + B) * dp + (1 + C) * (1 - B) * dn);
        out = 0.5f * (1 - T) * ((1 + C) * (1 + B) * dp + (1 - C) * (1 - B) * dn);
    }
};

f32 hermite(f32 p0, f32 m0, f32 p1, f32 m1, f32 u) {
    f32 u2 = u * u, u3 = u2 * u;
    return (2 * u3 - 3 * u2 + 1) * p0 + (-2 * u3 + 3 * u2) * p1 + (u3 - 2 * u2 + u) * m0 + (u3 - u2) * m1;
}

}  // namespace

void nif_anim_value(const NifShaderAnim &a, f32 t, f32 out[3]) {
    out[0] = out[1] = out[2] = 0.f;
    const u32 nc = a.ncomp < 3 ? a.ncomp : 3;
    if (!a.key_count || !a.key_type) {
        for (u32 c = 0; c < nc; c++) out[c] = a.value[c];
        return;
    }
    Curve cv{a, a.key_floats(), a.key_count, nc};
    const u32 n = cv.n;
    if (t <= cv.time(0) || n == 1) {
        for (u32 c = 0; c < nc; c++) out[c] = cv.val(0, c);
        return;
    }
    if (t >= cv.time(n - 1)) {
        for (u32 c = 0; c < nc; c++) out[c] = cv.val(n - 1, c);
        return;
    }
    u32 i = 0;
    while (i + 2 < n && cv.time(i + 1) <= t) i++;
    f32 t0 = cv.time(i), t1 = cv.time(i + 1);
    if (!(t1 > t0)) {
        for (u32 c = 0; c < nc; c++) out[c] = cv.val(i + 1, c);
        return;
    }
    f32 u = (t - t0) / (t1 - t0);
    for (u32 c = 0; c < nc; c++) {
        f32 p0 = cv.val(i, c), p1 = cv.val(i + 1, c);
        switch (a.key_type) {
        case 2: out[c] = hermite(p0, cv.tout(i, c), p1, cv.tin(i + 1, c), u); break;
        case 3: {
            f32 in0, out0, in1, out1;
            cv.kb(i, c, in0, out0);
            cv.kb(i + 1, c, in1, out1);
            out[c] = hermite(p0, out0, p1, in1, u);
            break;
        }
        case 5: out[c] = p0; break;  // constant: held until the next key
        default: out[c] = p0 + (p1 - p0) * u; break;
        }
    }
}

namespace {

struct Sampler {
    const NifShaderAnim &a;
    bool cosine;
    u32 nc;
    void at(f32 t, f32 v[3]) const {
        nif_anim_value(a, t, v);
        if (cosine)
            for (u32 c = 0; c < nc; c++) v[c] = std::cos(v[c] * 3.14159265358979f / 180.f);
    }
    OskMatAnimKey key(f32 t) const {
        OskMatAnimKey k{};
        k.time = t;
        at(t, k.value);
        return k;
    }
    f32 err(const OskMatAnimKey &a0, const OskMatAnimKey &a1, f32 t) const {
        f32 v[3];
        at(t, v);
        f32 u = (t - a0.time) / (a1.time - a0.time), e = 0;
        for (u32 c = 0; c < nc; c++) e = std::max(e, std::fabs(a0.value[c] + (a1.value[c] - a0.value[c]) * u - v[c]));
        return e;
    }
    void refine(const OskMatAnimKey &k0, const OskMatAnimKey &k1, f32 tol, int depth, std::vector<OskMatAnimKey> &out) const {
        if (!(k1.time > k0.time) || depth >= 8) return;
        f32 dt = k1.time - k0.time;
        // midpoint plus quarter points: an ease-in-out segment matches the chord at its midpoint
        f32 e = std::max(err(k0, k1, k0.time + 0.5f * dt),
                         std::max(err(k0, k1, k0.time + 0.25f * dt), err(k0, k1, k0.time + 0.75f * dt)));
        if (e <= tol) return;
        OskMatAnimKey km = key(k0.time + 0.5f * dt);
        refine(k0, km, tol, depth + 1, out);
        out.push_back(km);
        refine(km, k1, tol, depth + 1, out);
    }
};

}  // namespace

bool sample_shader_anim(const NifShaderAnim &a, bool deg_to_cos, f32 tol, u32 max_keys, std::vector<OskMatAnimKey> &out,
                        bool *resampled, bool *tol_raised) {
    out.clear();
    if (resampled) *resampled = false;
    if (tol_raised) *tol_raised = false;
    const u32 nc = a.ncomp < 3 ? a.ncomp : 3;
    Sampler s{a, deg_to_cos, nc};
    if (!a.key_count || !a.key_type) {
        // pose value only; -FLT_MAX ("not set") or non-finite = nothing to animate
        for (u32 c = 0; c < nc; c++)
            if (!std::isfinite(a.value[c]) || a.value[c] < -3.0e38f) return false;
        out.push_back(s.key(0.f));
        return true;
    }
    const u32 kf = a.key_floats(), n = a.key_count;
    for (size_t i = 0; i < a.keys.size(); i++)
        if (!std::isfinite(a.keys[i])) return false;
    for (u32 i = 1; i < n; i++)
        if (a.keys[(size_t)i * kf] < a.keys[(size_t)(i - 1) * kf]) return false;  // unsorted keys
    if (max_keys < 2) max_keys = 2;
    auto key_at = [&](u32 i) {  // key i exactly (value transformed)
        OskMatAnimKey k{};
        k.time = a.keys[(size_t)i * kf];
        for (u32 c = 0; c < nc; c++) {
            f32 v = a.keys[(size_t)i * kf + 1 + c];
            k.value[c] = deg_to_cos ? std::cos(v * 3.14159265358979f / 180.f) : v;
        }
        return k;
    };
    bool nonlinear = deg_to_cos || a.key_type == 2 || a.key_type == 3;
    for (int attempt = 0; attempt < 24; attempt++) {
        out.clear();
        out.push_back(key_at(0));
        for (u32 i = 1; i < n; i++) {
            OskMatAnimKey k = key_at(i);
            if (a.key_type == 5) {  // step: previous value up to this key's time, then this one
                OskMatAnimKey hold = out.back();
                hold.time = k.time;
                if (hold.time > out.back().time) out.push_back(hold);
            } else if (nonlinear) {
                s.refine(out.back(), k, tol, 0, out);
            }
            out.push_back(k);
        }
        if (out.size() <= max_keys) break;
        tol = tol > 0 ? tol * 2.f : 1e-4f;
        if (tol_raised) *tol_raised = true;
    }
    if (out.size() > max_keys) {  // still too long (dense step data): uniform resampling
        f32 t0 = a.keys[0], t1 = a.keys[(size_t)(n - 1) * kf];
        out.clear();
        for (u32 i = 0; i < max_keys; i++) out.push_back(s.key(t0 + (t1 - t0) * (f32)i / (f32)(max_keys - 1)));
    }
    if (resampled && (nonlinear || out.size() != n)) *resampled = true;
    // collapse a constant curve to one key
    bool constant = true;
    for (size_t i = 1; i < out.size() && constant; i++)
        for (u32 c = 0; c < nc; c++)
            if (out[i].value[c] != out[0].value[c]) constant = false;
    if (constant) out.resize(1);
    return true;
}

namespace {

// rest value of a target in the converted material (component 0..2)
f32 rest_value(const OskMaterial &m, u32 target, u32 c) {
    switch (target) {
    case OSK_MATANIM_UV_OFFSET_U: return m.uv_offset[0];
    case OSK_MATANIM_UV_OFFSET_V: return m.uv_offset[1];
    case OSK_MATANIM_UV_SCALE_U: return m.uv_scale[0];
    case OSK_MATANIM_UV_SCALE_V: return m.uv_scale[1];
    case OSK_MATANIM_EMISSIVE_MULT: return m.emissive[3];
    case OSK_MATANIM_ALPHA: return m.alpha;
    case OSK_MATANIM_EMISSIVE_COLOR: return m.emissive[c];
    case OSK_MATANIM_FALLOFF_START: return m.specular[0];
    case OSK_MATANIM_FALLOFF_STOP: return m.specular[1];
    case OSK_MATANIM_FALLOFF_START_OPACITY: return m.specular[2];
    case OSK_MATANIM_FALLOFF_STOP_OPACITY: return m.specular[3];
    case OSK_MATANIM_GLOSSINESS: return m.specular[3];
    case OSK_MATANIM_ALPHA_TEST_REF: return (f32)m.alpha_ref;
    }
    return NAN;  // specular colour / strength: compared via aux, never "at rest"
}

}  // namespace

std::vector<MatAnimTrack> build_matanim_tracks(const NifMaterial &m, const OskMaterial &rest, u32 &flags_out,
                                               MatAnimStats &st) {
    std::vector<MatAnimTrack> out;
    auto drop = [&](const std::string &why) {
        st.dropped++;
        st.dropped_why[why]++;
    };
    for (const NifShaderAnim &a : m.anims) {
        st.controllers++;
        /* Effect impact/spell NIFs (e.g. fxdragonfireimpact.nif) carry manager-controlled BSEffectShaderProperty
         * controllers with flags 0x0045 (bit 6 ManagerControlled, bit 3 Active clear) whose keys drive UV scroll &
         * alpha fade when the effect plays; export them alongside active / sequence-bound controllers. */
        const bool fx_mgr_ctlr = (a.flags & 0x40u) != 0 && a.key_count >= 2 &&
                                 (a.source == NifShaderAnim::EFFECT_FLOAT || a.source == NifShaderAnim::EFFECT_COLOR);
        if (!a.active() && a.sequence.empty() && !fx_mgr_ctlr) { drop("inactive controller"); continue; }
        int tgt = matanim_target(a);
        if (tgt < 0) { drop(fmt("%s variable %u (no runtime consumer)", a.ctlr_type.c_str(), a.variable)); continue; }
        if (m.kind == NifMaterial::OTHER) { drop("sky/other shader"); continue; }
        if ((tgt >= OSK_MATANIM_FALLOFF_START && tgt <= OSK_MATANIM_FALLOFF_STOP_OPACITY) &&
            !(rest.flags & OSK_MAT_EFFECT_FALLOFF)) {
            drop("falloff controller without Use_Falloff");
            continue;
        }
        if ((tgt == OSK_MATANIM_SPECULAR_COLOR || tgt == OSK_MATANIM_SPECULAR_STRENGTH || tgt == OSK_MATANIM_GLOSSINESS) &&
            !(rest.flags & OSK_MAT_SPECULAR)) {
            drop("specular controller without Specular");
            continue;
        }
        if (tgt == OSK_MATANIM_ALPHA_TEST_REF && !(rest.flags & OSK_MAT_ALPHA_TEST)) {
            drop("alpha test ref controller without alpha test");
            continue;
        }
        const bool cosine = tgt == OSK_MATANIM_FALLOFF_START || tgt == OSK_MATANIM_FALLOFF_STOP;
        // tolerance: 0.5 % of the curve's value range (floor 1e-4), measured on a dense pre-sample
        f32 lo = 1e30f, hi = -1e30f;
        if (a.key_count && a.key_type) {
            const u32 kf = a.key_floats();
            f32 t0 = a.keys[0], t1 = a.keys[(size_t)(a.key_count - 1) * kf];
            for (int i = 0; i <= 64; i++) {
                f32 v[3];
                nif_anim_value(a, t0 + (t1 - t0) * (f32)i / 64.f, v);
                for (u32 c = 0; c < a.ncomp && c < 3; c++) {
                    f32 x = cosine ? std::cos(v[c] * 3.14159265358979f / 180.f) : v[c];
                    lo = std::min(lo, x);
                    hi = std::max(hi, x);
                }
            }
        }
        f32 tol = std::max(1e-4f, hi > lo ? 0.005f * (hi - lo) : 0.f);
        MatAnimTrack tr;
        bool rs = false, raised = false;
        if (!sample_shader_anim(a, cosine, tol, OSK_MATANIM_MAX_KEYS, tr.keys, &rs, &raised)) {
            drop("no keys / unset value");
            continue;
        }
        tr.t.target = (u8)tgt;
        tr.t.cycle = (u8)std::min<u32>(a.cycle(), 2);
        tr.t.components = (u8)(a.ncomp == 3 ? 3 : 1);
        tr.t.frequency = a.frequency;
        tr.t.phase = a.phase;
        tr.t.start = a.start;
        tr.t.stop = a.stop;
        if (tgt == OSK_MATANIM_SPECULAR_COLOR) tr.t.aux[0] = m.specular_strength;
        if (tgt == OSK_MATANIM_SPECULAR_STRENGTH)
            for (int c = 0; c < 3; c++) tr.t.aux[c] = m.specular[c];
        if (tgt == OSK_MATANIM_ALPHA_TEST_REF)
            for (auto &k : tr.keys) k.value[0] = std::min(255.f, std::max(0.f, k.value[0]));
        tr.t.state = a.state;
        if (tr.keys.size() == 1) {  // constant: drop when it equals the rest value
            bool at_rest = true;
            for (u32 c = 0; c < tr.t.components; c++) {
                f32 r = rest_value(rest, (u32)tgt, c);
                if (!(std::fabs(r - tr.keys[0].value[c]) <= 1e-6f)) at_rest = false;
            }
            if (at_rest) { drop("constant at the rest value"); continue; }
        }
        size_t beside = 0;
        for (const MatAnimTrack &o : out) beside += o.t.state == tr.t.state;
        if (beside >= OSK_MATANIM_MAX_TRACKS) { drop("more than OSK_MATANIM_MAX_TRACKS tracks"); continue; }
        if (rs) st.resampled++;
        if (raised) st.tolerance_raised++;
        if (m.kind == NifMaterial::LIGHTING && (tgt == OSK_MATANIM_EMISSIVE_MULT || tgt == OSK_MATANIM_EMISSIVE_COLOR) &&
            (m.flags1 & SLSF1_OWN_EMIT))
            flags_out |= OSK_MAT_GLOW;  // rest multiple may be 0 (glow off at rest); the track switches it on
        tr.t.key_count = (u16)tr.keys.size();
        st.tracks++;
        st.keys += (u32)tr.keys.size();
        st.targets[matanim_target_name((u32)tgt)]++;
        out.push_back(std::move(tr));
    }
    return out;
}

std::vector<u8> write_matanim_table(const std::vector<std::vector<MatAnimTrack>> &per_material) {
    std::vector<OskMatAnimMaterial> mats;
    std::vector<OskMatAnimTrack> tracks;
    std::vector<OskMatAnimKey> keys;
    for (size_t mi = 0; mi < per_material.size(); mi++) {
        const auto &v = per_material[mi];
        if (v.empty()) continue;
        OskMatAnimMaterial am{};
        am.material = (u16)mi;
        am.track_first = (u16)tracks.size();
        am.track_count = (u16)std::min<size_t>(v.size(), OSK_MATANIM_MAX_STATE_TRACKS);
        for (u32 i = 0; i < am.track_count; i++) {
            OskMatAnimTrack t = v[i].t;
            t.key_first = (u16)keys.size();
            t.key_count = (u16)v[i].keys.size();
            keys.insert(keys.end(), v[i].keys.begin(), v[i].keys.end());
            tracks.push_back(t);
        }
        mats.push_back(am);
    }
    if (mats.empty() || keys.size() > 0xFFFF || tracks.size() > 0xFFFF) return {};
    OskMatAnimTable h{};
    h.magic = OSK_MATANIM_MAGIC;
    h.version = OSK_MATANIM_VERSION;
    h.material_count = (u16)mats.size();
    h.track_count = (u16)tracks.size();
    h.key_count = (u16)keys.size();
    std::vector<u8> b(sizeof h + mats.size() * sizeof(OskMatAnimMaterial) + tracks.size() * sizeof(OskMatAnimTrack) +
                      keys.size() * sizeof(OskMatAnimKey));
    u8 *p = b.data();
    std::memcpy(p, &h, sizeof h);
    p += sizeof h;
    std::memcpy(p, mats.data(), mats.size() * sizeof mats[0]);
    p += mats.size() * sizeof mats[0];
    std::memcpy(p, tracks.data(), tracks.size() * sizeof tracks[0]);
    p += tracks.size() * sizeof tracks[0];
    if (!keys.empty()) std::memcpy(p, keys.data(), keys.size() * sizeof keys[0]);
    return b;
}

std::string validate_matanim(const u8 *p, size_t n) {
    OskMeshHeader h;
    if (n < sizeof h) return "short payload";
    std::memcpy(&h, p, sizeof h);
    if (!(h.flags & OSK_MESH_F_MATANIM)) return std::string();
    u32 to = h.reserved[1];
    if ((to & 15) || (size_t)to + sizeof(OskMatAnimTable) > n) return "matanim table out of range";
    OskMatAnimTable t;
    std::memcpy(&t, p + to, sizeof t);
    if (t.magic != OSK_MATANIM_MAGIC || t.version != OSK_MATANIM_VERSION || !t.material_count) return "bad matanim table";
    size_t mo = to + sizeof t, tro = mo + (size_t)t.material_count * sizeof(OskMatAnimMaterial),
           ko = tro + (size_t)t.track_count * sizeof(OskMatAnimTrack), end = ko + (size_t)t.key_count * sizeof(OskMatAnimKey);
    if (end > n) return "matanim arrays out of range";
    for (u32 i = 0; i < t.material_count; i++) {
        OskMatAnimMaterial am;
        std::memcpy(&am, p + mo + i * sizeof am, sizeof am);
        if (am.material >= h.material_count) return "matanim material out of range";
        if (!am.track_count || am.track_count > OSK_MATANIM_MAX_STATE_TRACKS || am.track_first + am.track_count > t.track_count)
            return "matanim track range";
    }
    for (u32 i = 0; i < t.track_count; i++) {
        OskMatAnimTrack tr;
        std::memcpy(&tr, p + tro + i * sizeof tr, sizeof tr);
        if (tr.target >= OSK_MATANIM_TARGET_COUNT || tr.cycle > OSK_MATANIM_CLAMP) return "matanim bad target/cycle";
        if (tr.components != 1 && tr.components != 3) return "matanim bad components";
        if (!tr.key_count || tr.key_count > OSK_MATANIM_MAX_KEYS || tr.key_first + tr.key_count > t.key_count)
            return "matanim key range";
        if (!std::isfinite(tr.frequency) || !std::isfinite(tr.phase) || !std::isfinite(tr.start) || !std::isfinite(tr.stop))
            return "matanim non-finite timing";
        f32 prev = -1e30f;
        for (u32 k = 0; k < tr.key_count; k++) {
            OskMatAnimKey key;
            std::memcpy(&key, p + ko + (size_t)(tr.key_first + k) * sizeof key, sizeof key);
            if (!std::isfinite(key.time) || key.time < prev) return "matanim key times not non-decreasing";
            for (int c = 0; c < 3; c++)
                if (!std::isfinite(key.value[c])) return "matanim non-finite key";
            prev = key.time;
        }
    }
    return std::string();
}

}  // namespace oska
