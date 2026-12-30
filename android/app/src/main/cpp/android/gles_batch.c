/* Batches: what stands still and looks alike is drawn in one call. On the Tegra 3 a draw costs about 45 us in the driver
 * however small it is, and a village is 400 parts with 70 different looks.
 *
 * A batch holds the vertices of many parts, already turned into the world (float positions relative to the batch's origin),
 * for one look: program, textures and material. A part that has been drawn with the same matrix for a few frames is a
 * candidate; at most one batch a frame takes its candidates in and is uploaded again. Which parts are seen, and in which
 * detail, is decided every frame as before (gles_draw.c): each adds its indices to its batch's list, and a flush draws the
 * lists. Vertices of parts not seen for a while are dropped. Everything here runs on the thread that owns the context.
 * batch.txt "0" switches it off. */
#include "gles.h"
#include "gfx/gfx_merge.h"
#include "gfx/gfx_matanim.h"
#include <stdlib.h>

#define BV_MAX 24000u     /* vertices of a batch */
#define PART_IDX_MAX 9000u /* a bigger part is worth its own draw */
#define NPART 8192u
#define PROBE 12u
#define NBATCH 512u
#define RING 12           /* index buffers by turns: up to four a frame, and the chip is up to three frames behind */
#define STEADY 4u         /* frames a part must stand still */
#define UNSEEN 1200u      /* frames until its vertices may go */

typedef struct BVert { f32 p[3]; s8 n[4]; u16 uv[2]; u8 c[4]; } BVert; /* 24 B; n[3]: share of the sun */
typedef struct List { u16 *ix; u32 n, cap, first; f32 d0, d1; } List; /* what to draw now, and between which distances it is */
typedef struct Batch {
    u32 used, key, hash, seen;
    GlSub d;                 /* the look, taken from its first part */
    f32 org[3];
    GLuint vbo;
    BVert *v;
    u32 nv, dead, want;
    List l[2];               /* [1]: what is too far away for the shadows of things; its program is much cheaper */
    u32 anim, tinted;        /* see-through: hash of the material's motion; the frame `tint` is from */
    u8 emits;                /* solid: its glow has the colour `tint` (a window at night), as told by the weather or the hour */
    u8 tint[4];
    f32 mb[OSK_M_COUNT][4];  /* and the material as it is now */
} Batch;
typedef struct Part {
    u32 id;                  /* hash of all that identifies it, 0 = free */
    OskGpuMesh mesh;
    f32 w[12];
    u32 seen, steady;
    u32 base, nv;
    s16 batch;               /* where its vertices are, or (in = 0) where they should go; -1 not known */
    u16 sub;
    u8 in, shade, no;
} Part;

static Part s_part[NPART];
static Batch s_b[NBATCH];
static u32 s_nb, s_frame = STEADY + UNSEEN;
static GLuint s_ibo[RING];
static int s_ring, s_off = -1;
static u16 *s_all;
static u32 s_call;
static u32 s_bytes;

static u32 mix(u32 h, const void *p, u32 words) {
    const u32 *q = (const u32 *)p;
    for (u32 i = 0; i < words; i++) h = (h ^ q[i]) * 0x01000193u, h ^= h >> 15;
    return h;
}
static u32 look_hash(const GlSub *d, u32 key) {
    const u32 v[4] = {key, d->tex, d->glow, (u32)d->clamp | (u32)d->two_sided << 8};
    return mix(mix(2166136261u, v, 4), d->mat[OSK_M_EMIT], (OSK_M_COUNT - OSK_M_EMIT) * 4);
}
static int same_look(const Batch *b, const GlSub *d, u32 key) {
    return b->key == key && b->d.tex == d->tex && b->d.glow == d->glow && b->d.blend == d->blend && b->d.decal == d->decal && b->d.no_z == d->no_z &&
           (!d->blend || (b->d.bsrc == d->bsrc && b->d.bdst == d->bdst && b->d.sheer == d->sheer)) && (!(key & PF_SNOWPX) || b->d.normal == d->normal) && b->d.clamp == d->clamp && b->d.two_sided == d->two_sided &&
           (!gl_fx_kind(d) || (b->d.env == d->env && !((b->d.mflags ^ d->mflags) & OSK_MAT_EFFECT_LIT))) &&
           !memcmp(b->d.mat[OSK_M_EMIT], d->mat[OSK_M_EMIT], (OSK_M_COUNT - OSK_M_EMIT) * 16);
}

static void part_drop(Part *p) {
    if (p->in) s_b[p->batch].dead += p->nv;
    p->in = 0, p->id = 0;
}
static void batch_free(Batch *b) {
    if (b->vbo) {
        if (g_gl.vbo == b->vbo) gl_vbo(0);
        glDeleteBuffers(1, &b->vbo);
    }
    s_bytes -= b->nv * (u32)sizeof(BVert);
    free(b->v);
    free(b->l[0].ix), free(b->l[1].ix);
    memset(b, 0, sizeof *b);
}
static void compact(Batch *b) { /* the CPU side only; the upload follows */
    const s16 at = (s16)(b - s_b);
    BVert *v = (BVert *)malloc(BV_MAX * sizeof *v);
    if (!v) return;
    u32 n = 0;
    for (u32 i = 0; i < NPART; i++) {
        Part *p = &s_part[i];
        if (!p->id || !p->in || p->batch != at) continue;
        memcpy(v + n, b->v + p->base, p->nv * sizeof *v);
        p->base = n, n += p->nv;
    }
    free(b->v);
    s_bytes -= (b->nv - n) * (u32)sizeof *v;
    b->v = v, b->nv = n, b->dead = 0;
}
static u32 anim_hash(const GlMesh *g, const GlSub *d) {
    u32 h = d->track_count;
    for (u32 i = 0; i < d->track_count; i++) {
        OskMatAnimTrack t = d->tracks[i];
        h = mix(h, &g->keys[t.key_first], t.key_count * (u32)(sizeof(OskMatAnimKey) / 4u));
        t.key_first = 0;
        h = mix(h, &t, sizeof t / 4u);
    }
    return h;
}
static int batch_for(const GlMesh *g, const GlSub *d, u32 key, u32 nv, const f32 *w, const u8 *tint) {
    const int veil = gl_fx_kind(d);
    const u32 anim = veil ? anim_hash(g, d) : 0, h = look_hash(d, key) ^ anim;
    int spare = -1;
    for (u32 i = 0; i < s_nb; i++) {
        Batch *b = &s_b[i];
        if (!b->used) { spare = (int)i; continue; }
        if (b->hash != h || b->nv - b->dead + nv > BV_MAX || !same_look(b, d, key)) continue;
        if (veil && (b->anim != anim || (b->tinted == s_frame && memcmp(b->tint, tint, 4)))) continue;
        if (!veil && (b->emits != (tint[3] != 0) || (b->emits && memcmp(b->tint, tint, 4)))) continue;
        return (int)i;
    }
    if (spare < 0) {
        if (s_nb == NBATCH) return -1;
        spare = (int)s_nb++;
    }
    Batch *b = &s_b[spare];
    memset(b, 0, sizeof *b);
    b->used = 1, b->key = key, b->hash = h, b->d = *d, b->anim = anim;
    b->d.tracks = NULL, b->d.track_count = 0; /* (they are the mesh's) */
    b->emits = !veil && tint[3], memcpy(b->tint, tint, 4);
    b->org[0] = w[3], b->org[1] = w[7], b->org[2] = w[11];
    b->v = (BVert *)malloc(BV_MAX * sizeof *b->v);
    if (!b->v) { b->used = 0; return -1; }
    return spare;
}

static u32 part_verts(const GlMesh *g, const GlSub *d) {
    const u16 *ix = (const u16 *)(g->cpu + g->cpu_ib);
    u32 m = 0;
    for (int l = -1; l < (int)g->levels; l++) {
        const u32 f = l < 0 ? d->index_first : d->lod_first[l], n = l < 0 ? d->index_count : d->lod_count[l];
        for (u32 i = 0; i < n; i++) if (ix[f + i] > m) m = ix[f + i];
    }
    return m + 1;
}
static s8 n8(f32 v) { return (s8)(v > 127.f ? 127 : v < -127.f ? -127 : lrintf(v)); }
static void part_write(const Batch *b, const Part *p, const GlMesh *g, const GlSub *d, BVert *o) {
    const u32 st = osk_vertex_stride(g->layout);
    const u8 *s = g->cpu + d->vertex_off;
    const f32 *W = p->w, sun = d->smflags & OSK_SUBMESH_NO_SUN ? 0.f : 127.f * (1.f - p->shade / 255.f);
    f32 M[12];
    for (int r = 0; r < 3; r++) {
        M[r * 4 + 3] = W[r * 4 + 3] - b->org[r];
        for (int c = 0; c < 3; c++) M[r * 4 + 3] += W[r * 4 + c] * g->pos_bias[c], M[r * 4 + c] = W[r * 4 + c] * g->pos_scale[c];
    }
    for (u32 i = 0; i < p->nv; i++, s += st, o++) {
        const s16 *q = (const s16 *)(const void *)s;
        const s8 *n = (const s8 *)(s + 8);
        f32 t[3], l = 0.f;
        for (int r = 0; r < 3; r++) {
            o->p[r] = M[r * 4] * q[0] + M[r * 4 + 1] * q[1] + M[r * 4 + 2] * q[2] + M[r * 4 + 3];
            t[r] = W[r * 4] * n[0] + W[r * 4 + 1] * n[1] + W[r * 4 + 2] * n[2];
            l += t[r] * t[r];
        }
        l = l > 1e-9f ? 127.f / sqrtf(l) : 0.f;
        for (int r = 0; r < 3; r++) o->n[r] = n8(t[r] * l);
        o->n[3] = n8(sun);
        memcpy(o->uv, s + 12, 8);
    }
}

static void take_in(u32 at) { /* all candidates of a batch, then one upload */
    Batch *b = &s_b[at];
    if (b->dead) compact(b);
    const u32 before = b->nv;
    for (u32 i = 0; i < NPART; i++) {
        Part *p = &s_part[i];
        if (!p->id || p->in || p->batch != (s16)at || p->steady < STEADY) continue;
        const GlMesh *g = gl_mesh_get(p->mesh);
        if (!g || !g->cpu || p->sub >= g->sub_count || !same_look(b, &g->subs[p->sub], b->key)) { p->id = 0; continue; }
        if (b->nv + p->nv > BV_MAX) { p->batch = -1; continue; }
        part_write(b, p, g, &g->subs[p->sub], b->v + b->nv);
        p->base = b->nv, p->in = 1;
        b->nv += p->nv;
    }
    s_bytes += (b->nv - before) * (u32)sizeof(BVert);
    if (!b->vbo) glGenBuffers(1, &b->vbo);
    gl_vbo(b->vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(b->nv * sizeof(BVert)), b->v, GL_STATIC_DRAW);
}

void gl_batch_begin(void) { /* a new frame */
    if (s_off < 0) {
        char t[8] = "";
        FILE *f = fopen("ux0:data/opensk/batch.txt", "r");
        s_off = f && fgets(t, sizeof t, f) && t[0] == '0';
        if (f) fclose(f);
#ifdef OSK_PROF
        extern int g_prof_mode;
        g_prof_mode = t[0] - '0';
#endif
        OSK_LOGI("gles: batches %s", s_off ? "off" : "on");
    }
    if (s_off) return;
    s_frame++;
    u32 best = 0, at = 0;
    for (u32 i = 0; i < s_nb; i++) {
        Batch *b = &s_b[i];
        if (b->want > best) best = b->want, at = i;
        b->want = 0;
    }
    if (best) take_in(at);
    static u32 sweep; /* a part of the table a frame */
    for (u32 i = 0; i < NPART / 64; i++, sweep = (sweep + 1) % NPART) {
        Part *p = &s_part[sweep];
        if (p->id && (s_frame - p->seen > (p->in ? UNSEEN : 30u) || !gl_mesh_get(p->mesh))) part_drop(p);
    }
    static u32 bs;
    if (s_nb) {
        Batch *b = &s_b[bs++ % s_nb];
        if (b->used && b->nv == b->dead && s_frame - b->seen > 60u) {
            for (u32 i = 0; i < NPART; i++) if (s_part[i].id && s_part[i].batch == (s16)(b - s_b)) s_part[i].id = 0;
            batch_free(b);
        }
    }
}

static int shaded(u32 key) { /* do the shadows of things fall on such a batch (gl_batch_draw folds all but the glowing ones) */
    return gl_shade_on() && gl_shade_on_it(key | (key & PF_GLOW ? 0u : PF_FOLD));
}
/* Sheets of spray turn towards the player, a little with each step, and so were never seen to stand still while one walked. The way
 * a batch has it will do as long as that is no more than a pixel beside where it should be. s = its sphere, c = the middle of
 * that seen from the camera. (What such a turn moves goes along the line of sight.) */
static int fx_there(const f32 *a, const f32 *w, const f32 *s, const f32 c[3]) {
    const f32 l2 = c[0] * c[0] + c[1] * c[1] + c[2] * c[2], most = 1.f / gl_px_scale(); /* (x distance) */
    f32 off = 0.f;
    for (int j = 0; j < 4; j++) { /* its three axes, each as long as the sphere's radius, and its middle */
        f32 v[3], along = 0.f, k = 0.f;
        for (int i = 0; i < 3; i++) {
            const f32 *p = a + i * 4, *q = w + i * 4;
            v[i] = j < 3 ? (p[j] - q[j]) * s[3] : (p[0] - q[0]) * s[0] + (p[1] - q[1]) * s[1] + (p[2] - q[2]) * s[2] + p[3] - q[3];
            along += v[i] * c[i], k += v[i] * v[i];
        }
        k -= along * along / (l2 > 1.f ? l2 : 1.f);
        if (k > 0.f) off += k;
    }
    return off <= most * most * l2;
}
int gl_batch_add(const OskDrawItem *it, const GlSub *d, const GlMesh *g, u32 key, const OskMeshLodRange *runs, u32 nr, const f32 c[3], f32 r, f32 now) {
    if (s_off || !g->cpu || !it->world || d->index_count > PART_IDX_MAX) return 0;
    static const u8 k_plain[4]; /* as in draw_item: only an effect with Effect_Lighting takes the emittance colour */
    const int fx = gl_fx_kind(d);
    const u8 *tint = !fx ? (it->tint[3] ? it->tint : k_plain) : osk_draw_emittance(it) && (d->mflags & OSK_MAT_EFFECT_LIT) ? it->tint : k_plain;
    const u32 v[2] = {it->mesh, (u32)it->submesh | (fx ? 0u : (u32)it->sun_shade << 16)};
    const s32 at[3] = {(s32)floorf(it->world[3] / 128.f), (s32)floorf(it->world[7] / 128.f), (s32)floorf(it->world[11] / 128.f)};
    u32 id = fx ? mix(mix(2166136261u, v, 2), at, 3) : mix(mix(2166136261u, v, 2), it->world, 12);
    if (!id) id = 1;
    Part *p = NULL, *spare = NULL;
    for (u32 i = 0; i < PROBE; i++) {
        Part *q = &s_part[(id + i) % NPART];
        if (q->id == id && q->mesh == it->mesh && q->sub == it->submesh && (fx ? fx_there(q->w, it->world, d->sphere[3] > 0.f ? d->sphere : g->sphere, c) : !memcmp(q->w, it->world, 48))) { p = q; break; }
        if (!q->id) { if (!spare || spare->id) spare = q; }
        else if (!spare && !q->in && s_frame - q->seen > 1u) spare = q;
    }
    if (!p) { /* first time here */
        if (!spare) return 0;
        if (fx) /* it has turned too far: how it stood until now is of no more use */
            for (u32 i = 0; i < PROBE; i++) {
                Part *q = &s_part[(id + i) % NPART];
                if (q->id == id && q->mesh == it->mesh && q->sub == it->submesh && q->seen != s_frame && s_frame - q->seen < 4u &&
                    fabsf(q->w[3] - it->world[3]) + fabsf(q->w[7] - it->world[7]) + fabsf(q->w[11] - it->world[11]) < 32.f) { part_drop(q); break; }
            }
        memset(spare, 0, sizeof *spare);
        spare->id = id, spare->mesh = it->mesh, spare->sub = it->submesh, spare->shade = it->sun_shade;
        memcpy(spare->w, it->world, 48);
        spare->batch = -1, spare->seen = s_frame;
        return 0;
    }
    if (p->seen != s_frame) p->steady++;
    p->seen = s_frame;
    if (!p->in) {
        if (p->no || p->steady < STEADY) return 0;
        if (p->batch < 0) {
            p->nv = part_verts(g, d);
            if (p->nv > BV_MAX / 4) { p->no = 1; return 0; }
            p->batch = (s16)batch_for(g, d, key, p->nv, p->w, tint);
            if (p->batch < 0) return 0;
        }
        Batch *b = &s_b[p->batch];
        if (!b->used || b->key != key) { p->batch = -1; return 0; }
        b->want += p->nv, b->seen = s_frame;
        return 0;
    }
    Batch *b = &s_b[p->batch];
    if (b->key != key || b->d.tex != d->tex || b->d.glow != d->glow || (fx && b->d.env != d->env)) {
        if (b->key == key) part_drop(p); /* it got other textures (else: lights reach it, only for now) */
        return 0;
    }
    if (!fx && (b->emits || tint[3])) {
        if (b->emits && tint[3] && b->tinted != s_frame) b->tinted = s_frame, memcpy(b->tint, tint, 4);
        else if (!b->emits || memcmp(b->tint, tint, 4)) { /* switched on or off, or another lamp's */
            part_drop(p);
            return 0;
        }
    }
    if (fx) {
        if (b->tinted != s_frame) {
            b->tinted = s_frame;
            memcpy(b->tint, tint, 4);
            memcpy(b->mb, d->mat, sizeof b->mb);
            if (d->track_count) osk_matanim_eval(b->mb, &g->mats[d->material], d->tracks, d->track_count, g->keys, now, 0);
            if (tint[3]) {
                for (int i = 0; i < 4; i++) b->mb[OSK_M_EMIT][i] *= tint[i] / 255.f;
                b->mb[OSK_M_PARAMS][2] = 0.f;
            }
        } else if (memcmp(b->tint, tint, 4)) { /* the weather changes, and with it only some of them */
            part_drop(p);
            return 0;
        }
    }
    const f32 dist = gl_clip_dist(c), e = r * 1.3f, near = dist > e ? dist - e : 0.f;
    List *l = &b->l[near >= SHADE_FAR && shaded(key)];
    if (!l->n || near < l->d0) l->d0 = near;
    if (!l->n || dist + e > l->d1) l->d1 = dist + e;
    u32 n = 0;
    for (u32 i = 0; i < nr; i++) n += runs[i].index_count;
    if (l->n + n > l->cap) {
        const u32 c = (l->n + n) * 3 / 2 + 1024;
        u16 *x = (u16 *)realloc(l->ix, c * 2);
        if (!x) return 0;
        l->ix = x, l->cap = c;
    }
    const u16 *ix = (const u16 *)(g->cpu + g->cpu_ib);
    for (u32 i = 0; i < nr; i++) {
        osk_merge_rebase_u16(l->ix + l->n, ix + runs[i].index_first, runs[i].index_count, (u16)p->base);
        l->n += runs[i].index_count;
    }
    b->seen = s_frame;
    return 1;
}

void gl_batch_flush(void) {
    u32 n = 0;
    for (u32 i = 0; i < s_nb * 2; i++) {
        List *l = &s_b[i / 2].l[i & 1];
        l->first = n, n += l->n;
    }
    if (!n) return;
#ifdef OSK_PROF
    extern void gl_prof(int);
    gl_prof(0);
#endif
    if (n > s_call) {
        u16 *x = (u16 *)realloc(s_all, (n + n / 2) * 2);
        if (!x) return;
        s_all = x, s_call = n + n / 2;
    }
    for (u32 i = 0; i < s_nb * 2; i++) {
        const List *l = &s_b[i / 2].l[i & 1];
        if (l->n) memcpy(s_all + l->first, l->ix, l->n * 2);
    }
    if (!s_ibo[0]) glGenBuffers(RING, s_ibo);
    s_ring = (s_ring + 1) % RING;
    gl_ibo(s_ibo[s_ring]);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(n * 2), s_all, GL_STREAM_DRAW);
#ifdef OSK_PROF
    gl_prof(7);
#endif
    /* those of one program after another: a change of it costs a Tegra 3 more than a draw. (Cloud banks come first, as they came.) */
    static struct { u32 key; u16 at; } order[NBATCH * 2];
    u32 used = 0;
    for (u32 i = 0; i < s_nb * 2; i++) {
        const Batch *b = &s_b[i / 2];
        const List *l = &b->l[i & 1];
        if (!l->n) continue;
        const int veil = gl_veil_kind(&b->d, b->key);
        const u32 key = veil ? 0u : b->key | (l->d0 < SHADE_FAR && shaded(b->key) ? PF_SHADE : 0u);
        u32 j = used++;
        for (; j && order[j - 1].key > key; j--) order[j] = order[j - 1];
        order[j].key = key, order[j].at = (u16)i;
    }
    for (u32 q = 0; q < used; q++) {
        Batch *b = &s_b[order[q].at / 2];
        List *l = &b->l[order[q].at & 1];
        if (gl_fx_kind(&b->d)) gl_batch_draw_veil(&b->d, b->key, (const f32(*)[4])b->mb, b->org, b->vbo, l->first, l->n);
        else gl_batch_draw(&b->d, b->key, b->emits ? b->tint : NULL, b->org, b->vbo, l->first, l->n, l->d0, l->d1, (order[q].key & PF_SHADE) != 0);
        l->n = 0;
#ifdef OSK_PROF
        gl_prof(8);
#endif
        g_gl.ex.merged_draws_saved++;
    }
}
void gl_batch_info(u32 *batches, u32 *parts, u32 *kb) {
    *batches = *parts = 0;
    for (u32 i = 0; i < s_nb; i++) *batches += s_b[i].used;
    for (u32 i = 0; i < NPART; i++) *parts += s_part[i].id && s_part[i].in;
    *kb = s_bytes >> 10;
}
