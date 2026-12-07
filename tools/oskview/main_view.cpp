// osk-view: host-side software renderer for converted OSKP content. Owner: lead.
//
// Purpose: validate converter output (placement, transforms, UVs, textures, terrain) on the desktop
// and produce reference renders from a camera, independent of the Vita renderer. Not a runtime path.
//
//   osk-view --data DIR [--x X --y Y --z Z | --cell CX CY] [--yaw DEG --pitch DEG --fov DEG]
//            [--radius N] [--w 960 --h 544] [--out file.png] [--terrain-repeat R] [--no-tex]
// Paks read from DIR: world_tamriel.osk, meshes.osk, textures.osk (any missing pak is skipped).
#include "pak_view.h"
#include "tex_decode.h"

#include <osk/hash.h>
#include <osk/mesh.h>
#include <osk/texture.h>
#include <osk/world.h>

#include <zlib.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

using namespace osk;

namespace {

struct V3 { float x, y, z; };
static inline V3 v3(float x, float y, float z) { return {x, y, z}; }
static inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
static inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static inline V3 norm(V3 a) { float l = std::sqrt(dot(a, a)); return l > 0 ? a * (1.f / l) : a; }

static float half_to_float(u16 h) {
    u32 s = (h >> 15) & 1, e = (h >> 10) & 31, m = h & 1023;
    float v;
    if (e == 0) v = std::ldexp((float)m, -24);
    else if (e == 31) v = m ? NAN : INFINITY;
    else v = std::ldexp((float)(m | 1024), (int)e - 25);
    return s ? -v : v;
}

// ---------------------------------------------------------------- camera
struct Camera {
    V3 pos;
    float yaw, pitch, fov;  // radians; yaw 0 = +Y (north), increasing clockwise (towards +X), Skyrim-like
    float znear = 10.f, zfar = 300000.f;
    int w, h;
    V3 fwd, right, up;
    float tan_half;
    void setup() {
        fwd = norm(v3(std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), std::sin(pitch)));
        right = norm(cross(fwd, v3(0, 0, 1)));
        up = cross(right, fwd);
        tan_half = std::tan(fov * 0.5f);  // vertical fov
    }
    // camera space: x right, y up, z forward(depth)
    V3 to_cam(V3 p) const { V3 d = p - pos; return v3(dot(d, right), dot(d, up), dot(d, fwd)); }
};

// ---------------------------------------------------------------- framebuffer
struct Frame {
    int w, h;
    std::vector<float> rgb, depth;
    void init(int W, int H, V3 sky) {
        w = W; h = H;
        rgb.assign((size_t)w * h * 3, 0);
        depth.assign((size_t)w * h, 1e30f);
        for (int y = 0; y < h; y++) {
            float t = (float)y / h;
            V3 c = sky * (1.0f - 0.35f * (1 - t));
            for (int x = 0; x < w; x++) { float *p = &rgb[((size_t)y * w + x) * 3]; p[0] = c.x; p[1] = c.y; p[2] = c.z; }
        }
    }
};

struct Vert {  // camera-space vertex with attributes
    V3 c;          // camera space position
    float u, v;
    V3 col;        // lit colour (vertex colour * lighting)
    float w[4];    // terrain weights
};

struct Shade {
    const Texture *tex = nullptr;
    const Texture *layers[5] = {};
    int nlayers = 0;  // >0 => terrain splat
    bool alpha_test = false;
    float alpha_ref = 0.5f;
    bool two_sided = false;
};

struct Raster {
    Frame *fb;
    const Camera *cam;
    V3 fog_color;
    float fog_near, fog_far;
    u64 tris_in = 0, tris_drawn = 0, pixels = 0;

    void project(const Vert &v, float &sx, float &sy) const {
        float inv = 1.f / v.c.z;
        float ndc_x = v.c.x * inv / (cam->tan_half * (float)fb->w / fb->h);
        float ndc_y = v.c.y * inv / cam->tan_half;
        sx = (ndc_x * 0.5f + 0.5f) * fb->w;
        sy = (0.5f - ndc_y * 0.5f) * fb->h;
    }

    static Vert lerp(const Vert &a, const Vert &b, float t) {
        Vert r;
        r.c = a.c + (b.c - a.c) * t;
        r.u = a.u + (b.u - a.u) * t;
        r.v = a.v + (b.v - a.v) * t;
        r.col = a.col + (b.col - a.col) * t;
        for (int i = 0; i < 4; i++) r.w[i] = a.w[i] + (b.w[i] - a.w[i]) * t;
        return r;
    }

    void tri(const Vert &a, const Vert &b, const Vert &c, const Shade &s) {
        tris_in++;
        const float zn = cam->znear;
        const Vert *in[3] = {&a, &b, &c};
        Vert poly[4];
        int n = 0;
        for (int i = 0; i < 3; i++) {
            const Vert &p = *in[i], &q = *in[(i + 1) % 3];
            bool pin = p.c.z >= zn, qin = q.c.z >= zn;
            if (pin) poly[n++] = p;
            if (pin != qin) poly[n++] = lerp(p, q, (zn - p.c.z) / (q.c.z - p.c.z));
        }
        if (n < 3) return;
        draw(poly[0], poly[1], poly[2], s);
        if (n == 4) draw(poly[0], poly[2], poly[3], s);
    }

    void draw(const Vert &a, const Vert &b, const Vert &c, const Shade &s) {
        float ax, ay, bx, by, cx, cy;
        project(a, ax, ay); project(b, bx, by); project(c, cx, cy);
        float area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
        if (std::fabs(area) < 1e-6f) return;
        // Converted meshes and terrain wind CCW around outward normals (verified on real data).
        if (!s.two_sided && area > 0) return;  // CCW (outward) front faces appear with area < 0 in y-down screen space
        int x0 = std::max(0, (int)std::floor(std::min({ax, bx, cx})));
        int x1 = std::min(fb->w - 1, (int)std::ceil(std::max({ax, bx, cx})));
        int y0 = std::max(0, (int)std::floor(std::min({ay, by, cy})));
        int y1 = std::min(fb->h - 1, (int)std::ceil(std::max({ay, by, cy})));
        if (x0 > x1 || y0 > y1) return;
        tris_drawn++;
        float iz[3] = {1.f / a.c.z, 1.f / b.c.z, 1.f / c.c.z};
        // texture LOD: texels per pixel estimate from uv area vs screen area
        int mip = 0;
        const Texture *t0 = s.nlayers ? s.layers[0] : s.tex;
        if (t0 && t0->w) {
            float uv_area = std::fabs((b.u - a.u) * (c.v - a.v) - (b.v - a.v) * (c.u - a.u)) * t0->w * t0->h;
            float ratio = uv_area / std::fabs(area);
            if (ratio > 1) mip = (int)(0.5f * std::log2(ratio));
        }
        float inv_area = 1.f / area;
        for (int y = y0; y <= y1; y++) {
            float py = y + 0.5f;
            for (int x = x0; x <= x1; x++) {
                float px = x + 0.5f;
                float w0 = ((bx - px) * (cy - py) - (by - py) * (cx - px)) * inv_area;
                float w1 = ((cx - px) * (ay - py) - (cy - py) * (ax - px)) * inv_area;
                float w2 = 1.f - w0 - w1;
                if (w0 < 0 || w1 < 0 || w2 < 0) continue;
                float zi = w0 * iz[0] + w1 * iz[1] + w2 * iz[2];
                float z = 1.f / zi;
                float &dz = fb->depth[(size_t)y * fb->w + x];
                if (z >= dz) continue;
                float p0 = w0 * iz[0] * z, p1 = w1 * iz[1] * z, p2 = w2 * iz[2] * z;
                float u = p0 * a.u + p1 * b.u + p2 * c.u;
                float v = p0 * a.v + p1 * b.v + p2 * c.v;
                V3 col = a.col * p0 + b.col * p1 + c.col * p2;
                float rgba[4] = {1, 1, 1, 1};
                if (s.nlayers) {
                    float wl[4];
                    for (int i = 0; i < 4; i++) wl[i] = p0 * a.w[i] + p1 * b.w[i] + p2 * c.w[i];
                    float base = 1.f - (wl[0] + wl[1] + wl[2] + wl[3]);
                    if (base < 0) base = 0;
                    float acc[3] = {0, 0, 0};
                    for (int l = 0; l < s.nlayers; l++) {
                        float wt = l == 0 ? base : wl[l - 1];
                        if (wt <= 0.001f || !s.layers[l]) continue;
                        float tc[4];
                        s.layers[l]->sample(u, v, mip, tc);
                        acc[0] += tc[0] * wt; acc[1] += tc[1] * wt; acc[2] += tc[2] * wt;
                    }
                    rgba[0] = acc[0]; rgba[1] = acc[1]; rgba[2] = acc[2];
                } else if (s.tex) {
                    s.tex->sample(u, v, mip, rgba);
                    if (s.alpha_test && rgba[3] < s.alpha_ref) continue;
                }
                dz = z;
                pixels++;
                float f = (z - fog_near) / (fog_far - fog_near);
                f = f < 0 ? 0 : (f > 1 ? 1 : f);
                float *o = &fb->rgb[((size_t)y * fb->w + x) * 3];
                o[0] = rgba[0] * col.x * (1 - f) + fog_color.x * f;
                o[1] = rgba[1] * col.y * (1 - f) + fog_color.y * f;
                o[2] = rgba[2] * col.z * (1 - f) + fog_color.z * f;
            }
        }
    }
};

// ---------------------------------------------------------------- scene
struct Viewer {
    PakSet paks;
    std::unordered_map<u64, Texture> texcache;
    bool use_tex = true;
    V3 sun = norm(v3(0.4f, 0.3f, 0.85f));
    V3 sun_col = v3(1.0f, 0.95f, 0.85f), amb = v3(0.42f, 0.45f, 0.52f);
    float terrain_repeat = 1.0f;  // texture repeats per quadrant (verify against Skyrim)
    u64 missing_tex = 0, missing_mesh = 0;

    const Texture *texture(u64 key) {
        if (!use_tex || !key) return nullptr;
        auto it = texcache.find(key);
        if (it != texcache.end()) return it->second.w ? &it->second : nullptr;
        Texture &t = texcache[key];
        u32 size = 0;
        const u8 *p = paks.get(key, &size);
        if (!p || !decode_texture(p, size, t)) { missing_tex++; t.w = 0; return nullptr; }
        return &t;
    }

    V3 light(V3 n) const {
        float d = dot(n, sun);
        if (d < 0) d = 0;
        return amb + sun_col * d;
    }

    void draw_mesh(Raster &r, const Camera &cam, const OskMeshHeader *m, const float *wm) {
        const u8 *base = (const u8 *)m;
        const OskSubmesh *subs = (const OskSubmesh *)(base + m->submesh_offset);
        const OskMaterial *mats = (const OskMaterial *)(base + m->material_offset);
        const u8 *vb = base + m->vertex_offset;
        const u16 *ib = (const u16 *)(base + m->index_offset);
        u32 stride = m->vertex_stride;
        std::vector<Vert> vs;
        for (u32 si = 0; si < m->submesh_count; si++) {
            const OskSubmesh &sm = subs[si];
            const OskMaterial &mat = mats[sm.material < m->material_count ? sm.material : 0];
            if (mat.flags & (OSK_MAT_ALPHA_BLEND | OSK_MAT_EFFECT)) continue;  // opaque reference only
            Shade sh;
            sh.tex = texture(mat.diffuse_key);
            sh.alpha_test = (mat.flags & OSK_MAT_ALPHA_TEST) != 0;
            sh.alpha_ref = mat.alpha_ref / 255.f;
            sh.two_sided = (mat.flags & OSK_MAT_TWO_SIDED) != 0;
            vs.resize(sm.vertex_count);
            for (u32 i = 0; i < sm.vertex_count; i++) {
                const u8 *v = vb + (size_t)(sm.vertex_first + i) * stride;
                const s16 *q = (const s16 *)v;
                V3 op = v3(q[0] * m->pos_scale[0] + m->pos_bias[0], q[1] * m->pos_scale[1] + m->pos_bias[1],
                           q[2] * m->pos_scale[2] + m->pos_bias[2]);
                const s8 *nq = (const s8 *)(v + 8);
                V3 on = v3(nq[0] / 127.f, nq[1] / 127.f, nq[2] / 127.f);
                const u16 *uv = (const u16 *)(v + 12);
                const u8 *col = v + 16;
                V3 wp = op, wn = on;
                if (wm) {
                    wp = v3(wm[0] * op.x + wm[1] * op.y + wm[2] * op.z + wm[3], wm[4] * op.x + wm[5] * op.y + wm[6] * op.z + wm[7],
                            wm[8] * op.x + wm[9] * op.y + wm[10] * op.z + wm[11]);
                    wn = norm(v3(wm[0] * on.x + wm[1] * on.y + wm[2] * on.z, wm[4] * on.x + wm[5] * on.y + wm[6] * on.z,
                                 wm[8] * on.x + wm[9] * on.y + wm[10] * on.z));
                }
                Vert &o = vs[i];
                o.c = cam.to_cam(wp);
                o.u = half_to_float(uv[0]) * mat.uv_scale[0] + mat.uv_offset[0];
                o.v = half_to_float(uv[1]) * mat.uv_scale[1] + mat.uv_offset[1];
                V3 vc = (mat.flags & OSK_MAT_VERTEX_COLOR) ? v3(col[0] / 255.f, col[1] / 255.f, col[2] / 255.f) : v3(1, 1, 1);
                V3 l = light(wn);
                if (sh.two_sided) l = amb + sun_col * std::fabs(dot(wn, sun));
                o.col = v3(vc.x * l.x, vc.y * l.y, vc.z * l.z);
            }
            for (u32 i = 0; i + 2 < sm.index_count; i += 3) {
                const u16 *t = ib + sm.index_first + i;
                if (t[0] >= sm.vertex_count || t[1] >= sm.vertex_count || t[2] >= sm.vertex_count) continue;
                r.tri(vs[t[0]], vs[t[1]], vs[t[2]], sh);
            }
        }
    }

    void draw_terrain(Raster &r, const Camera &cam, const OskTerrainHeader *th) {
        const u8 *base = (const u8 *)th;
        const u16 *ib = (const u16 *)(base + th->index_offset);
        for (int q = 0; q < 4; q++) {
            const OskTerrainQuad &qd = th->quad[q];
            Shade sh;
            sh.nlayers = qd.layer_count ? qd.layer_count : 1;
            for (int l = 0; l < sh.nlayers && l < 5; l++) sh.layers[l] = texture(qd.layer_keys[l]);
            const u8 *vb = base + qd.vertex_offset;
            const u8 *wb = base + qd.weight_offset;
            Vert vs[OSK_TERRAIN_QUAD_VERTS * OSK_TERRAIN_QUAD_VERTS];
            for (int i = 0; i < OSK_TERRAIN_QUAD_VERTS * OSK_TERRAIN_QUAD_VERTS; i++) {
                const s16 *p = (const s16 *)(vb + i * 16);
                V3 wp = v3(p[0] * th->pos_scale[0] + th->pos_bias[0], p[1] * th->pos_scale[1] + th->pos_bias[1],
                           p[2] * th->pos_scale[2] + th->pos_bias[2]);
                const s8 *n = (const s8 *)(vb + i * 16 + 8);
                const u8 *c = vb + i * 16 + 12;
                V3 l = light(norm(v3(n[0] / 127.f, n[1] / 127.f, n[2] / 127.f)));
                Vert &o = vs[i];
                o.c = cam.to_cam(wp);
                int gx = i % OSK_TERRAIN_QUAD_VERTS, gy = i / OSK_TERRAIN_QUAD_VERTS;
                o.u = gx / 16.f * terrain_repeat;
                o.v = 1.f - gy / 16.f * terrain_repeat;
                o.col = v3(c[0] / 255.f * l.x, c[1] / 255.f * l.y, c[2] / 255.f * l.z);
                for (int k = 0; k < 4; k++) o.w[k] = wb[i * 4 + k] / 255.f;
            }
            for (u32 i = 0; i + 2 < th->index_count; i += 3)
                r.tri(vs[ib[i]], vs[ib[i + 1]], vs[ib[i + 2]], sh);
        }
    }
};

bool write_png(const char *path, const Frame &fb) {
    std::vector<u8> raw;
    raw.reserve((size_t)(fb.w * 3 + 1) * fb.h);
    for (int y = 0; y < fb.h; y++) {
        raw.push_back(0);
        for (int x = 0; x < fb.w * 3; x++) {
            float v = fb.rgb[(size_t)y * fb.w * 3 + x];
            v = v < 0 ? 0 : (v > 1 ? 1 : v);
            raw.push_back((u8)(std::pow(v, 1.0f) * 255.f + 0.5f));
        }
    }
    uLongf zlen = compressBound(raw.size());
    std::vector<u8> z(zlen);
    compress2(z.data(), &zlen, raw.data(), raw.size(), 6);
    FILE *f = std::fopen(path, "wb");
    if (!f) return false;
    auto be32 = [&](u32 v) { u8 b[4] = {(u8)(v >> 24), (u8)(v >> 16), (u8)(v >> 8), (u8)v}; std::fwrite(b, 1, 4, f); };
    auto chunk = [&](const char *type, const u8 *data, u32 len) {
        be32(len);
        u32 crc = crc32(0, (const Bytef *)type, 4);
        std::fwrite(type, 1, 4, f);
        if (len) { std::fwrite(data, 1, len, f); crc = crc32(crc, data, len); }
        be32(crc);
    };
    static const u8 sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    std::fwrite(sig, 1, 8, f);
    u8 ihdr[13] = {(u8)(fb.w >> 24), (u8)(fb.w >> 16), (u8)(fb.w >> 8), (u8)fb.w, (u8)(fb.h >> 24), (u8)(fb.h >> 16),
                   (u8)(fb.h >> 8), (u8)fb.h, 8, 2, 0, 0, 0};
    chunk("IHDR", ihdr, 13);
    chunk("IDAT", z.data(), (u32)zlen);
    chunk("IEND", nullptr, 0);
    std::fclose(f);
    return true;
}

}  // namespace

int main(int argc, char **argv) {
    std::string data = "/Users/jwalr/OpenSK-Vita-data", out = "view.png";
    Camera cam{};
    cam.w = 960; cam.h = 544;
    float yaw_deg = 0, pitch_deg = -10, fov_deg = 65 * 544.f / 960.f * 1.3f;
    bool have_pos = false, have_cell = false;
    int cell_x = 0, cell_y = 0, radius = 2;
    u32 world_form = 0x3C;
    Viewer vw;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&]() { return (i + 1 < argc) ? argv[++i] : (char *)"0"; };
        if (a == "--data") data = next();
        else if (a == "--out") out = next();
        else if (a == "--x") { cam.pos.x = (float)atof(next()); have_pos = true; }
        else if (a == "--y") cam.pos.y = (float)atof(next());
        else if (a == "--z") cam.pos.z = (float)atof(next());
        else if (a == "--cell") { cell_x = atoi(next()); cell_y = atoi(next()); have_cell = true; }
        else if (a == "--yaw") yaw_deg = (float)atof(next());
        else if (a == "--pitch") pitch_deg = (float)atof(next());
        else if (a == "--fov") fov_deg = (float)atof(next());
        else if (a == "--radius") radius = atoi(next());
        else if (a == "--w") cam.w = atoi(next());
        else if (a == "--h") cam.h = atoi(next());
        else if (a == "--world") world_form = (u32)strtoul(next(), nullptr, 0);
        else if (a == "--terrain-repeat") vw.terrain_repeat = (float)atof(next());
        else if (a == "--no-tex") vw.use_tex = false;
        else { std::fprintf(stderr, "unknown arg %s\n", a.c_str()); return 2; }
    }
    PakView world, meshes, textures;
    bool hw = world.open(data + "/world_tamriel.osk");
    bool hm = meshes.open(data + "/meshes.osk");
    bool ht = textures.open(data + "/textures.osk");
    std::printf("paks: world=%d meshes=%d textures=%d\n", hw, hm, ht);
    if (hw) vw.paks.paks.push_back(&world);
    if (hm) vw.paks.paks.push_back(&meshes);
    if (ht) vw.paks.paks.push_back(&textures);
    if (!hw) { std::fprintf(stderr, "no world pak\n"); return 1; }

    if (have_cell && !have_pos) {
        cam.pos = v3((cell_x + 0.5f) * OSK_CELL_SIZE, (cell_y + 0.5f) * OSK_CELL_SIZE, 0);
    }
    int ccx = (int)std::floor(cam.pos.x / OSK_CELL_SIZE), ccy = (int)std::floor(cam.pos.y / OSK_CELL_SIZE);
    if (!have_pos) {
        // place the camera 300 units above the terrain at the cell centre if available
        u32 sz;
        auto *th = (const OskTerrainHeader *)vw.paks.get(osk_synth_key(OSK_ASSET_TERRAIN, world_form, (u32)ccx, (u32)ccy), &sz);
        cam.pos.z = th ? (th->z_min + th->z_max) * 0.5f + 600.f : 2000.f;
    }
    cam.yaw = yaw_deg * (float)M_PI / 180.f;
    cam.pitch = pitch_deg * (float)M_PI / 180.f;
    cam.fov = fov_deg * (float)M_PI / 180.f;
    cam.setup();

    Frame fb;
    V3 sky = v3(0.62f, 0.70f, 0.80f);
    fb.init(cam.w, cam.h, sky);
    Raster r{&fb, &cam, sky, 4000.f, OSK_CELL_SIZE * (radius + 0.5f)};
    auto t0 = std::chrono::steady_clock::now();
    int cells = 0, refs = 0;
    for (int cy = ccy - radius; cy <= ccy + radius; cy++) {
        for (int cx = ccx - radius; cx <= ccx + radius; cx++) {
            u32 sz;
            auto *th = (const OskTerrainHeader *)vw.paks.get(osk_synth_key(OSK_ASSET_TERRAIN, world_form, (u32)cx, (u32)cy), &sz);
            if (th && th->magic == OSK_TERRAIN_MAGIC) vw.draw_terrain(r, cam, th);
            auto *ch = (const OskCellHeader *)vw.paks.get(osk_synth_key(OSK_ASSET_CELL, world_form, (u32)cx, (u32)cy), &sz);
            if (!ch || ch->magic != OSK_CELL_MAGIC) continue;
            cells++;
            const u8 *cb = (const u8 *)ch;
            const OskCellRef *rf = (const OskCellRef *)(cb + ch->ref_offset);
            const u64 *mk = (const u64 *)(cb + ch->mesh_offset);
            for (u32 i = 0; i < ch->ref_count; i++) {
                const OskCellRef &ref = rf[i];
                if (ref.mesh_index == 0xFFFF || (ref.flags & (OSK_REFF_MARKER | OSK_REFF_DISABLED))) continue;
                auto *m = (const OskMeshHeader *)vw.paks.get(mk[ref.mesh_index]);
                if (!m || m->magic != OSK_MESH_MAGIC) { vw.missing_mesh++; continue; }
                vw.draw_mesh(r, cam, m, ref.world);
                refs++;
            }
        }
    }
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    write_png(out.c_str(), fb);
    std::printf("cam (%.0f %.0f %.0f) cell (%d,%d) yaw %.1f pitch %.1f | cells %d refs %d tris %llu drawn %llu px %llu | "
                "missing mesh %llu tex %llu | %.0f ms -> %s\n",
                cam.pos.x, cam.pos.y, cam.pos.z, ccx, ccy, yaw_deg, pitch_deg, cells, refs, (unsigned long long)r.tris_in,
                (unsigned long long)r.tris_drawn, (unsigned long long)r.pixels, (unsigned long long)vw.missing_mesh,
                (unsigned long long)vw.missing_tex, ms, out.c_str());
    return 0;
}
