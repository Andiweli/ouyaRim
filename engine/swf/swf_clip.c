/* Display list and timelines, the player's public interface, drawing. */
#include "swf_int.h"

static float wf(u32 w) {
    float f;
    memcpy(&f, &w, 4);
    return f;
}

void swfi_mul(const float *a, const float *b, float *o) { /* apply b, then a */
    float r[6] = {a[0] * b[0] + a[2] * b[1], a[1] * b[0] + a[3] * b[1], a[0] * b[2] + a[2] * b[3], a[1] * b[2] + a[3] * b[3],
                  a[0] * b[4] + a[2] * b[5] + a[4], a[1] * b[4] + a[3] * b[5] + a[5]};
    memcpy(o, r, sizeof r);
}
static void from_matrix(Clip *c) {
    const float *m = c->m;
    float det = m[0] * m[3] - m[1] * m[2];
    c->xs = hypotf(m[0], m[1]) * 100.f;
    c->ys = hypotf(m[2], m[3]) * (det < 0 ? -100.f : 100.f);
    c->rot = c->xs != 0 ? atan2f(m[1], m[0]) * 57.29578f : 0;
}
static void to_matrix(Clip *c) {
    float r = c->rot / 57.29578f, s = sinf(r), k = cosf(r);
    if (c->rot == 0) s = 0, k = 1;
    c->m[0] = c->xs * 0.01f * k;
    c->m[1] = c->xs * 0.01f * s;
    c->m[2] = -c->ys * 0.01f * s;
    c->m[3] = c->ys * 0.01f * k;
    c->moved = 1;
}
void swfi_world(Clip *c, float m[6]) {
    memcpy(m, c->m, sizeof c->m);
    for (Clip *q = c->parent; q; q = q->parent) swfi_mul(q->m, m, m);
}

static void grow(float b[4], int *any, const float *m, float x0, float y0, float x1, float y1) {
    float xs[2] = {x0, x1}, ys[2] = {y0, y1};
    for (int i = 0; i < 4; i++) {
        float x = m[0] * xs[i & 1] + m[2] * ys[i >> 1] + m[4], y = m[1] * xs[i & 1] + m[3] * ys[i >> 1] + m[5];
        if (!*any) {
            b[0] = b[2] = x;
            b[1] = b[3] = y;
            *any = 1;
        }
        if (x < b[0]) b[0] = x;
        if (x > b[2]) b[2] = x;
        if (y < b[1]) b[1] = y;
        if (y > b[3]) b[3] = y;
    }
}
int swfi_bounds(P *p, Clip *c, const float *m, float b[4], int any) {
    if (c->kind == 1) {
        const u32 *r = PAK(p, char_rec(p, c->ch)[1]);
        if (r[4]) grow(b, &any, m, wf(r[0]), wf(r[1]), wf(r[2]), wf(r[3]));
    } else if (c->kind == 3) {
        if (c->tx->dirty) swfi_text_layout(p, c->tx);
        grow(b, &any, m, c->tx->x0, c->tx->y0, c->tx->x1, c->tx->y1);
    }
    for (u32 i = 0; i < c->nkid; i++) {
        float k[6];
        swfi_mul(m, c->kid[i]->m, k);
        any = swfi_bounds(p, c->kid[i], k, b, any);
    }
    return any;
}

Clip *swfi_clip_child(Clip *c, Str *name) {
    for (u32 i = 0; i < c->nkid; i++)
        if (c->kid[i]->name == name) return c->kid[i];
    return NULL;
}
void swfi_path(Clip *c, char *out, size_t n) {
    if (!c->parent) {
        snprintf(out, n, "_level0");
        return;
    }
    swfi_path(c->parent, out, n);
    size_t l = strlen(out);
    if (l < n) snprintf(out + l, n - l, ".%s", c->name ? c->name->c : "?");
}
u32 swfi_export(P *p, const char *name) {
    const u32 *e = PAK(p, p->h[8]);
    for (u32 i = p->h[7]; i-- > 0;) /* the main movie's own exports come last */
        if (!strcmp((const char *)PAK(p, e[i * 2]), name)) return e[i * 2 + 1];
    return 0;
}

/* ---- script properties -------------------------------------------------------------------------------------------- */
static int size_of(P *p, Clip *c, float *w, float *h) {
    float b[4] = {0, 0, 0, 0};
    swfi_bounds(p, c, c->m, b, 0);
    *w = b[2] - b[0];
    *h = b[3] - b[1];
    return 1;
}
int swfi_clip_get(P *p, Clip *c, Str *k, Val *out) {
    float w, h;
    if (c->kind == 3 && swfi_text_get_prop(p, c, k, out)) return 1;
    if (k->c[0] != '_') return 0;
    if (k == p->a._x) *out = V_num(c->m[4]);
    else if (k == p->a._y) *out = V_num(c->m[5]);
    else if (k == p->a._parent) *out = V_clip(c->parent);
    else if (k == p->a._visible) *out = V_bool(c->visible);
    else if (k == p->a._alpha) *out = V_num(roundf(c->mul[3] * 10000.f) / 100.f);
    else if (k == p->a._xscale) *out = V_num(roundf(c->xs * 1000.f) / 1000.f);
    else if (k == p->a._yscale) *out = V_num(roundf(c->ys * 1000.f) / 1000.f);
    else if (k == p->a._rotation) *out = V_num(roundf(c->rot * 1000.f) / 1000.f);
    else if (k == p->a._width) size_of(p, c, &w, &h), *out = V_num(w);
    else if (k == p->a._height) size_of(p, c, &w, &h), *out = V_num(h);
    else if (k == p->a._name) *out = V_str(c->name ? c->name : p->a.empty);
    else if ((k == p->a._currentframe || k == p->a._currentFrame)) *out = V_num(c->frame + 1);
    else if (k == p->a._totalframes || k == p->a._framesloaded) *out = V_num(c->nframes);
    else if (k == p->a._root || k == p->a._level0) *out = V_clip(p->root);
    else if (k == p->a._target) *out = V_str(swfi_tostr(p, V_clip(c)));
    else if (k == p->a._url) *out = V_str(p->a.empty);
    else if (k == p->a._xmouse || k == p->a._ymouse) {
        float m[6];
        swfi_world(c, m);
        float x = p->mx - m[4], y = p->my - m[5], det = m[0] * m[3] - m[1] * m[2];
        if (fabsf(det) < 1e-9f) det = 1;
        *out = V_num(k == p->a._xmouse ? (m[3] * x - m[2] * y) / det : (m[0] * y - m[1] * x) / det);
    } else
        return 0;
    return 1;
}
int swfi_clip_set(P *p, Clip *c, Str *k, Val v) {
    if (c->kind == 3 && swfi_text_set_prop(p, c, k, v)) return 1;
    if (k->c[0] != '_') return 0;
    if (k == p->a._visible) {
        c->visible = (u8)swfi_bool(p, v);
        return 1;
    }
    if (k == p->a._name) {
        c->name = swfi_tostr(p, v);
        return 1;
    }
    int known = k == p->a._x || k == p->a._y || k == p->a._alpha || k == p->a._xscale || k == p->a._yscale || k == p->a._rotation ||
                k == p->a._width || k == p->a._height;
    if (!known) return k == p->a._parent || (k == p->a._currentframe || k == p->a._currentFrame) || k == p->a._totalframes;
    double d = swfi_num(p, v);
    if (isnan(d) || isinf(d)) return 1;
    float f = (float)d, w, h;
    if (k == p->a._x) c->m[4] = f, c->moved = 1;
    else if (k == p->a._y) c->m[5] = f, c->moved = 1;
    else if (k == p->a._alpha) c->mul[3] = f / 100.f, c->recolored = 1;
    else if (k == p->a._xscale) c->xs = f, to_matrix(c);
    else if (k == p->a._yscale) c->ys = f, to_matrix(c);
    else if (k == p->a._rotation) c->rot = fmodf(f, 360.f), to_matrix(c);
    else {
        size_of(p, c, &w, &h);
        if (k == p->a._width) {
            if (w > 0.001f) c->xs *= f / w;
        } else if (h > 0.001f) c->ys *= f / h;
        to_matrix(c);
    }
    return 1;
}

/* ---- display list ------------------------------------------------------------------------------------------------- */
static void push_job(P *p, int queue, Clip *c, u8 kind, const u8 *code, u32 len) {
    if (p->nq[queue] == p->cq[queue]) {
        u32 nc = p->cq[queue] ? p->cq[queue] * 2 : 64;
        Job *nq = realloc(p->q[queue], nc * sizeof *nq);
        if (!nq) return;
        p->q[queue] = nq;
        p->cq[queue] = nc;
    }
    Job *j = &p->q[queue][p->nq[queue]++];
    j->c = c;
    j->kind = kind;
    j->code = code;
    j->len = len;
}
static int construct(P *p, Clip *c) {
    Val k = V_obj(c->o.proto);
    (void)k;
    Prop *pr = c->o.proto && c->o.proto != p->pMovieClip ? swfi_own(c->o.proto, p->a.constructor) : NULL;
    Val fn = V_undef();
    if (pr) fn = pr->v;
    if (c->inst) { /* registered class */
        Str *nm = NULL;
        const u32 *e = PAK(p, p->h[8]);
        for (u32 i = 0; i < p->h[7]; i++)
            if (e[i * 2 + 1] == c->ch) {
                Prop *cl = swfi_own(p->classes, swfi_cstr(p, (const char *)PAK(p, e[i * 2])));
                if (cl && is_func(cl->v)) {
                    fn = cl->v;
                    nm = cl->k;
                }
            }
        if (!nm || !is_func(fn)) return 0;
        swfi_call(p, fn.o, V_clip(c), 0, NULL, c->o.proto);
    }
    return 1;
}
void swfi_drain(P *p) {
    if (p->draining) return;
    p->draining = 1;
    for (u32 guard = 0; guard < 100000; guard++) {
        int k = p->hq[0] < p->nq[0] ? 0 : p->hq[1] < p->nq[1] ? 1 : -1;
        if (k < 0) break;
        Job j = p->q[k][p->hq[k]++];
        if (j.c->gone) continue;
        if (j.kind == 0) construct(p, j.c);
        else if (j.kind == 1) {
            j.c->loaded = 1;
            if (j.c->kind == 2) swfi_callm(p, V_clip(j.c), p->a.onLoad, 0, NULL);
        } else
            swfi_run(p, j.c, j.code, j.len);
    }
    p->hq[0] = p->nq[0] = p->hq[1] = p->nq[1] = 0;
    p->draining = 0;
}

void swfi_sort_kid(Clip *c) {
    Clip *q = c->parent;
    if (!q) return;
    u32 i = 0;
    while (i < q->nkid && q->kid[i] != c) i++;
    if (i == q->nkid) return;
    while (i > 0 && q->kid[i - 1]->depth > c->depth) q->kid[i] = q->kid[i - 1], q->kid[--i] = c;
    while (i + 1 < q->nkid && q->kid[i + 1]->depth < c->depth) q->kid[i] = q->kid[i + 1], q->kid[++i] = c;
}
static void detach(Clip *c) {
    Clip *q = c->parent;
    if (!q) return;
    for (u32 i = 0; i < q->nkid; i++)
        if (q->kid[i] == c) {
            memmove(q->kid + i, q->kid + i + 1, (q->nkid - i - 1u) * sizeof *q->kid);
            q->nkid--;
            break;
        }
}
static void mark_gone(P *p, Clip *c) {
    if (c->gone) return;
    if (c->kind == 2 && c->loaded) swfi_callm(p, V_clip(c), p->a.onUnload, 0, NULL);
    c->gone = 1;
    if (as_clip(p->focus) == c) p->focus = V_null();
    if (p->hover == c) p->hover = NULL;
    if (p->press == c) p->press = NULL;
    for (u32 i = 0; i < c->nkid; i++) mark_gone(p, c->kid[i]);
}
void swfi_remove(P *p, Clip *c) {
    if (!c->parent) return;
    detach(c);
    mark_gone(p, c);
}

static void apply_place(Clip *c, const u32 *pl) {
    if (c->place == pl) return;
    c->place = pl;
    if (!c->moved) {
        for (int i = 0; i < 6; i++) c->m[i] = wf(pl[5 + i]);
        from_matrix(c);
    }
    if (!c->recolored)
        for (int i = 0; i < 4; i++) c->mul[i] = wf(pl[11 + i]), c->add[i] = wf(pl[15 + i]);
    c->clip_depth = pl[2];
}

/* Shows frame f of the clip's timeline: what the timeline put there, not what scripts attached. */
static void show_frame(P *p, Clip *c, u32 f) {
    const u32 *sp = PAK(p, char_rec(p, c->ch)[1]);
    const u32 *fr = (const u32 *)PAK(p, sp[1]) + f * 4;
    const u32 *list = PAK(p, fr[1]);
    for (u32 i = 0; i < c->nkid;) {
        Clip *k = c->kid[i];
        int keep = 1;
        if (k->timeline) {
            keep = 0;
            for (u32 j = 0; j < fr[0]; j++) {
                const u32 *pl = PAK(p, list[j]);
                if ((s32)pl[0] - 16384 == k->depth && pl[1] == k->ch &&
                    (!pl[3] || (k->name && !strcmp((const char *)PAK(p, pl[3]), k->name->c)) || k->place == pl))
                    keep = 1;
            }
        }
        if (keep) i++;
        else swfi_remove(p, k);
    }
    for (u32 j = 0; j < fr[0]; j++) {
        const u32 *pl = PAK(p, list[j]);
        s32 depth = (s32)pl[0] - 16384;
        Clip *have = NULL;
        for (u32 i = 0; i < c->nkid; i++)
            if (c->kid[i]->depth == depth) have = c->kid[i];
        if (have) {
            if (have->timeline) apply_place(have, pl);
            continue;
        }
        swfi_place(p, c, pl[1], depth, pl[3] ? swfi_cstr(p, (const char *)PAK(p, pl[3])) : NULL, pl, V_undef(), 0);
    }
    c->frame = (u16)f;
    const u32 *ac = PAK(p, fr[3]);
    for (u32 j = 0; j < fr[2]; j++) push_job(p, 1, c, 2, PAK(p, ac[j * 2]), ac[j * 2 + 1]);
}
void swfi_goto(P *p, Clip *c, int f) {
    if (c->kind != 2 || c->gone || f < 0) return;
    if (f >= c->nframes) f = c->nframes - 1;
    if (f == c->frame) return;
    show_frame(p, c, (u32)f);
}
int swfi_label(P *p, Clip *c, Val v) {
    if (v.t == SWF_NUM) return (int)v.n - 1;
    Str *s = swfi_tostr(p, v);
    if (c->kind != 2 || c->ch == 0) return -1;
    const u32 *sp = PAK(p, char_rec(p, c->ch)[1]);
    const u32 *lb = PAK(p, sp[3]);
    for (u32 i = 0; i < sp[2]; i++)
        if (!strcmp((const char *)PAK(p, lb[i * 2]), s->c)) return (int)lb[i * 2 + 1];
    if (s->len && s->c[0] >= '0' && s->c[0] <= '9') return atoi(s->c) - 1;
    return -1;
}

/* ch 0: empty clip, 0xFFFFFFFF: empty text field */
Clip *swfi_place(P *p, Clip *parent, u32 ch, s32 depth, Str *name, const u32 *place, Val init, int immediate) {
    if (parent->gone) return NULL;
    int guard = 0;
    for (Clip *q = parent; q; q = q->parent) guard++;
    if (guard > 48) return NULL;
    Clip *c = swfi_alloc_obj(p, sizeof *c, K_CLIP, p->pMovieClip);
    c->kind = ch == 0 ? 2 : ch == 0xFFFFFFFFu ? 3 : (u8)char_rec(p, ch)[0];
    c->ch = ch == 0xFFFFFFFFu ? 0 : ch;
    c->visible = c->playing = 1;
    c->parent = parent;
    c->depth = depth;
    c->m[0] = c->m[3] = 1;
    c->xs = c->ys = 100;
    for (int i = 0; i < 4; i++) c->mul[i] = 1;
    c->nframes = 1;
    if (name) c->name = name;
    else if (c->kind != 1) {
        char b[32];
        snprintf(b, sizeof b, "instance%u", (unsigned)++p->inst);
        c->name = swfi_cstr(p, b);
    }
    if (place) {
        c->timeline = 1;
        apply_place(c, place);
        c->visible = (u8)(place[4] & 1);
    }
    /* a script's attach replaces whatever is at that depth */
    if (!place)
        for (u32 i = 0; i < parent->nkid; i++)
            if (parent->kid[i]->depth == depth) {
                swfi_remove(p, parent->kid[i]);
                break;
            }
    if (parent->nkid == parent->ckid) {
        u16 nc = (u16)(parent->ckid ? parent->ckid * 2 : 4);
        Clip **nk = realloc(parent->kid, nc * sizeof *nk);
        if (!nk) return NULL;
        parent->kid = nk;
        parent->ckid = nc;
    }
    parent->kid[parent->nkid++] = c;
    swfi_sort_kid(c);
    if (c->kind == 3) {
        c->o.proto = p->pTextField;
        c->tx = swfi_text_new(p, c->ch);
        return c;
    }
    if (c->kind != 2) return c;
    if (init.t == SWF_OBJ)
        for (u32 i = 0; i < init.o->n; i++)
            if (init.o->props[i].k) swfi_set(p, V_clip(c), init.o->props[i].k, init.o->props[i].v);
    const u32 *e = PAK(p, p->h[8]);
    for (u32 i = 0; ch && i < p->h[7]; i++)
        if (e[i * 2 + 1] == ch) {
            Prop *cl = swfi_own(p->classes, swfi_cstr(p, (const char *)PAK(p, e[i * 2])));
            if (cl && is_func(cl->v)) {
                Val pr = swfi_get(p, cl->v, p->a.prototype, NULL);
                if (pr.t == SWF_OBJ) c->o.proto = pr.o;
                c->inst = 1;
            }
        }
    if (place && place[19]) push_job(p, 0, c, 2, PAK(p, place[19]), place[20]);
    if (c->inst && !immediate) push_job(p, 0, c, 0, NULL, 0);
    push_job(p, 1, c, 1, NULL, 0);
    if (ch) {
        const u32 *sp = PAK(p, char_rec(p, ch)[1]);
        c->nframes = (u16)sp[0];
        show_frame(p, c, 0);
    }
    if (c->inst && immediate) construct(p, c);
    return c;
}

/* ---- time --------------------------------------------------------------------------------------------------------- */
static void collect(Clip *c, Clip **out, u32 *n, u32 cap) {
    if (c->kind != 2) return;
    if (*n < cap) out[(*n)++] = c;
    for (u32 i = 0; i < c->nkid; i++) collect(c->kid[i], out, n, cap);
}
static void tick(P *p) {
    enum { MAX = 2048 };
    Clip **all = malloc(MAX * sizeof *all);
    if (!all) return;
    u32 n = 0;
    collect(p->root, all, &n, MAX);
    for (u32 i = 0; i < n; i++) {
        Clip *c = all[i];
        if (c->gone) continue;
        if (c->loaded && (c->has_enter || swfi_find(&c->o, p->a.onEnterFrame, NULL)))
            swfi_callm(p, V_clip(c), p->a.onEnterFrame, 0, NULL);
    }
    for (u32 i = 0; i < n; i++) {
        Clip *c = all[i];
        if (!c->gone && c->playing && c->nframes > 1) show_frame(p, c, c->frame + 1u < c->nframes ? c->frame + 1u : 0);
    }
    free(all);
    swfi_drain(p);
}
void swf_advance(P *p, float dt) {
    if (dt > 0.1f) dt = 0.1f;
    p->ops = 0;
    if (p->nobj + p->nstr > p->gc_at) swfi_gc(p);
    p->now += dt;
    for (u32 i = 0; i < p->ntimer; i++) {
        if (p->timer[i].at > p->now) continue;
        Timer t = p->timer[i];
        if (t.once) p->timer[i] = p->timer[--p->ntimer], i--;
        else {
            p->timer[i].at += t.every;
            if (p->timer[i].at < p->now) p->timer[i].at = p->now + t.every;
        }
        if (is_func(t.fn)) swfi_call(p, t.fn.o, t.obj, t.argc, t.argv, NULL);
        else if (!(as_clip(t.obj) && as_clip(t.obj)->gone)) swfi_callm(p, t.obj, swfi_tostr(p, t.fn), t.argc, t.argv);
        swfi_drain(p);
    }
    float fps = wf(p->h[4]);
    if (!(fps >= 1.f)) fps = 30.f;
    p->acc += dt * fps;
    for (int guard = 0; p->acc >= 1.f && guard < 4; guard++) {
        p->acc -= 1.f;
        tick(p);
    }
    if (p->acc > 1.f) p->acc = 0;
    p->total_ops += p->ops;
}

void swf_key(P *p, int code, int down) {
    p->ops = 0;
    p->key_code = code;
    p->keys[code & 255] = (u8)(down != 0);
    swfi_broadcast(p, p->listeners_key, down ? p->a.onKeyDown : p->a.onKeyUp, 0, NULL);
    swfi_drain(p);
}

static int has_handler(P *p, Clip *c) {
    Str *k[] = {p->a.onPress, p->a.onRelease, p->a.onRollOver};
    for (int i = 0; i < 3; i++) {
        Prop *pr = swfi_find(&c->o, k[i], NULL);
        if (pr && is_func(pr->v)) return 1;
    }
    return 0;
}
static Clip *pick(P *p, Clip *c, const float *pm) {
    if (!c->visible || c->kind != 2) return NULL;
    float m[6], b[4];
    swfi_mul(pm, c->m, m);
    if (has_handler(p, c)) {
        if (swfi_bounds(p, c, m, b, 0) && p->mx >= b[0] && p->mx <= b[2] && p->my >= b[1] && p->my <= b[3]) return c;
        return NULL;
    }
    for (u32 i = c->nkid; i-- > 0;) {
        Clip *r = pick(p, c->kid[i], m);
        if (r) return r;
    }
    return NULL;
}
void swf_mouse(P *p, float x, float y, int down) {
    static const float id[6] = {1, 0, 0, 1, 0, 0};
    p->ops = 0;
    p->mx = x;
    p->my = y;
    swfi_broadcast(p, p->listeners_mouse, p->a.onMouseMove, 0, NULL);
    Clip *c = pick(p, p->root, id);
    if (c != p->hover) {
        Clip *o = p->hover;
        p->hover = c;
        if (o && !o->gone) swfi_callm(p, V_clip(o), p->a.onRollOut, 0, NULL);
        if (c) swfi_callm(p, V_clip(c), p->a.onRollOver, 0, NULL);
    }
    if (down > 0) {
        swfi_broadcast(p, p->listeners_mouse, p->a.onMouseDown, 0, NULL);
        p->press = p->hover;
        if (p->press && !p->press->gone) swfi_callm(p, V_clip(p->press), p->a.onPress, 0, NULL);
    } else if (down == 0) {
        swfi_broadcast(p, p->listeners_mouse, p->a.onMouseUp, 0, NULL);
        Clip *o = p->press;
        p->press = NULL;
        if (o && !o->gone) swfi_callm(p, V_clip(o), o == p->hover ? p->a.onRelease : p->a.onReleaseOutside, 0, NULL);
    }
    swfi_drain(p);
}

/* ---- drawing ------------------------------------------------------------------------------------------------------ */
/* A clip with a scaling grid: its edges and corners keep their size, the middle takes up the scaling. */
typedef struct Grid { float g[4], b[4], s[2], m[6]; } Grid; /* grid and contents (x0 y0 x1 y1), the clip's scale and matrix */
typedef struct DrawState { SwfEmit emit; void *user; const Grid *grid; } DrawState;
static u32 pack_rgba(const float *c) {
    u32 r = 0;
    for (int i = 0; i < 4; i++) {
        float v = c[i] < 0 ? 0 : c[i] > 1 ? 1 : c[i];
        r |= (u32)(v * 255.f + 0.5f) << (i * 8);
    }
    return r;
}
static int clip_quad(SwfQuad *q, const float *c) { /* upright quads only; 0 = nothing left */
    float x0 = q->x[0], y0 = q->y[0], x1 = q->x[2], y1 = q->y[2];
    if (x1 <= c[0] || x0 >= c[2] || y1 <= c[1] || y0 >= c[3] || x1 <= x0 || y1 <= y0) return 0;
    float nx0 = x0 < c[0] ? c[0] : x0, nx1 = x1 > c[2] ? c[2] : x1, ny0 = y0 < c[1] ? c[1] : y0, ny1 = y1 > c[3] ? c[3] : y1;
    float du = (q->u1 - q->u0) / (x1 - x0), dv = (q->v1 - q->v0) / (y1 - y0);
    q->u1 = q->u0 + (nx1 - x0) * du;
    q->u0 += (nx0 - x0) * du;
    q->v1 = q->v0 + (ny1 - y0) * dv;
    q->v0 += (ny0 - y0) * dv;
    q->x[0] = q->x[3] = nx0, q->x[1] = q->x[2] = nx1;
    q->y[0] = q->y[1] = ny0, q->y[2] = q->y[3] = ny1;
    return 1;
}
/* one picture of a shape, in the space of matrix m */
static void draw_quad(P *p, DrawState *ds, const float *m, const u32 *q, const float r[4], const float uv[4], const float *mul, const float *add,
                      const float *clip) {
    SwfQuad o;
    const float xs[4] = {r[0], r[2], r[2], r[0]}, ys[4] = {r[1], r[1], r[3], r[3]};
    for (int k = 0; k < 4; k++) {
        o.x[k] = m[0] * xs[k] + m[2] * ys[k] + m[4];
        o.y[k] = m[1] * xs[k] + m[3] * ys[k] + m[5];
    }
    o.img = (s32)q[0];
    o.u0 = uv[0], o.v0 = uv[1], o.u1 = uv[2], o.v1 = uv[3];
    float col[4];
    for (int k = 0; k < 4; k++) col[k] = (float)((q[9] >> (k * 8)) & 255u) / 255.f * mul[k] + (k == 3 || o.img < 0 ? add[k] : 0.f);
    o.rgba = pack_rgba(col);
    o.add = 0;
    if (o.img >= 0 && add[0] + add[1] + add[2] > 0.002f) {
        float ac[4] = {add[0], add[1], add[2], 0};
        o.add = pack_rgba(ac);
    }
    o.axis = fabsf(m[1]) < 1e-4f && fabsf(m[2]) < 1e-4f;
    if (o.axis) {
        if (o.x[1] < o.x[0]) { /* mirrored */
            float t = o.x[0];
            o.x[0] = o.x[3] = o.x[1];
            o.x[1] = o.x[2] = t;
            t = o.u0, o.u0 = o.u1, o.u1 = t;
        }
        if (o.y[2] < o.y[0]) {
            float t = o.y[0];
            o.y[0] = o.y[1] = o.y[2];
            o.y[2] = o.y[3] = t;
            t = o.v0, o.v0 = o.v1, o.v1 = t;
        }
        if (!clip_quad(&o, clip)) return;
    }
    if (!(o.rgba >> 24)) return;
    p->quads++;
    ds->emit(ds->user, &o);
}
static float grid_at(const Grid *g, int a, float x) { /* where the grid puts x, before the clip's own scale */
    const float b0 = g->b[a], b1 = g->b[a + 2], g0 = g->g[a], g1 = g->g[a + 2], s = g->s[a];
    float k = 1.f / s;
    if (g0 - b0 + b1 - g1 > s * (b1 - b0)) k = (b1 - b0) / (g0 - b0 + b1 - g1);
    const float e0 = b0 + (g0 - b0) * k, e1 = b1 - (b1 - g1) * k;
    return x <= g0 ? b0 + (x - b0) * k : x >= g1 ? b1 - (b1 - x) * k : e0 + (x - g0) * (e1 - e0) / (g1 - g0);
}
static void draw_gridded(P *p, DrawState *ds, const Clip *c, const u32 *q, const float *mul, const float *add, const float *clip) {
    const Grid *g = ds->grid;
    float lo[2], hi[2], uv0[2] = {wf(q[5]), wf(q[6])}, uv1[2] = {wf(q[7]), wf(q[8])}, cut[2][4];
    for (int a = 0; a < 2; a++) {
        const float s = c->m[a * 3], t = c->m[4 + a];
        lo[a] = s * wf(q[1 + a]) + t, hi[a] = s * wf(q[3 + a]) + t;
        if (s < 0) {
            float v = lo[a];
            lo[a] = hi[a], hi[a] = v;
            v = uv0[a], uv0[a] = uv1[a], uv1[a] = v;
        }
        if (hi[a] <= lo[a]) return;
        for (int i = 0; i < 4; i++) {
            const float at = i == 0 ? lo[a] : i == 3 ? hi[a] : g->g[a + (i - 1) * 2];
            cut[a][i] = at < lo[a] ? lo[a] : at > hi[a] ? hi[a] : at;
        }
    }
    for (int i = 0; i < 9; i++) {
        const int x = i % 3, y = i / 3;
        if (cut[0][x + 1] <= cut[0][x] || cut[1][y + 1] <= cut[1][y]) continue;
        const float r[4] = {grid_at(g, 0, cut[0][x]), grid_at(g, 1, cut[1][y]), grid_at(g, 0, cut[0][x + 1]), grid_at(g, 1, cut[1][y + 1])};
        const float du = (uv1[0] - uv0[0]) / (hi[0] - lo[0]), dv = (uv1[1] - uv0[1]) / (hi[1] - lo[1]);
        const float uv[4] = {uv0[0] + (cut[0][x] - lo[0]) * du, uv0[1] + (cut[1][y] - lo[1]) * dv, uv0[0] + (cut[0][x + 1] - lo[0]) * du,
                             uv0[1] + (cut[1][y + 1] - lo[1]) * dv};
        draw_quad(p, ds, g->m, q, r, uv, mul, add, clip);
    }
}
static int scaling_grid(P *p, Clip *c, const float *m, Grid *g) {
    if (p->h[1] < 3 || c->kind != 2 || !c->ch || c->ch == 0xFFFFFFFFu) return 0;
    const u32 *sp = PAK(p, char_rec(p, c->ch)[1]);
    if (!sp[4]) return 0;
    static const float one[6] = {1, 0, 0, 1, 0, 0};
    for (int i = 0; i < 4; i++) g->g[i] = wf(sp[5 + i]);
    g->s[0] = hypotf(c->m[0], c->m[1]), g->s[1] = hypotf(c->m[2], c->m[3]);
    if (g->s[0] < 1e-3f || g->s[1] < 1e-3f || (fabsf(g->s[0] - 1.f) < 1e-3f && fabsf(g->s[1] - 1.f) < 1e-3f)) return 0;
    if (!swfi_bounds(p, c, one, g->b, 0)) return 0;
    for (int a = 0; a < 2; a++) /* the middle lies inside the contents */
        if (g->g[a] < g->b[a] || g->g[a + 2] > g->b[a + 2] || g->g[a + 2] <= g->g[a]) return 0;
    memcpy(g->m, m, sizeof g->m);
    return 1;
}
static void draw_clip(P *p, Clip *c, const float *pm, const float *pmul, const float *padd, const float *clip, DrawState *ds, int guard) {
    if (!c->visible || guard > 48) return;
    float m[6], mul[4], add[4];
    swfi_mul(pm, c->m, m);
    for (int i = 0; i < 4; i++) {
        mul[i] = pmul[i] * c->mul[i];
        add[i] = pmul[i] * c->add[i] + padd[i];
    }
    if (mul[3] + add[3] <= 0.002f) return;
    if (c->kind == 1) {
        const u32 *r = PAK(p, char_rec(p, c->ch)[1]);
        const u32 *q = r + 5;
        for (u32 i = 0; i < r[4]; i++, q += 10) {
            const float b[4] = {wf(q[1]), wf(q[2]), wf(q[3]), wf(q[4])}, uv[4] = {wf(q[5]), wf(q[6]), wf(q[7]), wf(q[8])};
            if (ds->grid && fabsf(c->m[1]) < 1e-4f && fabsf(c->m[2]) < 1e-4f) draw_gridded(p, ds, c, q, mul, add, clip);
            else draw_quad(p, ds, m, q, b, uv, mul, add, clip);
        }
        return;
    }
    if (c->kind == 3) {
        swfi_text_draw(p, c->tx, m, mul, add, ds->emit, ds->user, clip,
                       p->h[1] >= 2 && c->place && c->place[22] ? c->place + 22 : NULL);
        return;
    }
    if (c->picture) { /* the one movie that has one gives it this size */
        static const u32 q[10] = {(u32)SWF_PICTURE, [9] = 0xFFFFFFFFu};
        static const float r[4] = {0, 0, 800, 450}, uv[4] = {0, 0, 1, 1};
        draw_quad(p, ds, m, q, r, uv, mul, add, clip);
        return;
    }
    float sub[4];
    memcpy(sub, clip, sizeof sub);
    s32 until = -0x7FFFFFFF;
    if (c->mask && !c->mask->gone) {
        float w[6], b[4];
        swfi_world(c->mask, w);
        float s[6] = {p->scale, 0, 0, p->scale, 0, 0};
        swfi_mul(s, w, w);
        if (swfi_bounds(p, c->mask, w, b, 0)) {
            if (b[0] > sub[0]) sub[0] = b[0];
            if (b[1] > sub[1]) sub[1] = b[1];
            if (b[2] < sub[2]) sub[2] = b[2];
            if (b[3] < sub[3]) sub[3] = b[3];
        }
    }
    float mask[4];
    Grid grid;
    const int gridded = scaling_grid(p, c, m, &grid);
    for (u32 i = 0; i < c->nkid; i++) {
        Clip *k = c->kid[i];
        if (k->clip_depth) {
            float w[6], b[4];
            swfi_mul(m, k->m, w);
            memcpy(mask, sub, sizeof mask);
            if (swfi_bounds(p, k, w, b, 0)) {
                if (b[0] > mask[0]) mask[0] = b[0];
                if (b[1] > mask[1]) mask[1] = b[1];
                if (b[2] < mask[2]) mask[2] = b[2];
                if (b[3] < mask[3]) mask[3] = b[3];
            }
            until = (s32)k->clip_depth - 16384;
            continue;
        }
        ds->grid = gridded && k->kind == 1 ? &grid : NULL;
        draw_clip(p, k, m, mul, add, k->depth <= until ? mask : sub, ds, guard + 1);
    }
}
void swf_draw_at(P *p, float scale, float x, float y, const float clip[4], SwfEmit emit, void *user) {
    DrawState ds = {emit, user, NULL};
    const float m[6] = {scale, 0, 0, scale, x, y}, one[4] = {1, 1, 1, 1}, zero[4] = {0, 0, 0, 0}, was = p->scale;
    p->quads = 0;
    p->scale = scale;
    draw_clip(p, p->root, m, one, zero, clip, &ds, 0);
    p->scale = was;
}
void swf_draw(P *p, SwfEmit emit, void *user) {
    static const float clip[4] = {0, 0, 960, 544};
    swf_draw_at(p, p->scale, 0, (544.f - wf(p->h[3]) * p->scale) * 0.5f, clip, emit, user);
}

/* ---- player ------------------------------------------------------------------------------------------------------- */
SwfPlayer *swf_open(const void *pak, u32 size, SwfExt ext, void *user) {
    const u32 *h = pak;
    if (size < 128 || h[0] != 0x4657534Fu || h[1] < 1 || h[1] > 3 || h[19] != size) return NULL;
    P *p = calloc(1, sizeof *p);
    if (!p) return NULL;
    p->pak = pak;
    p->size = size;
    p->h = h;
    p->ext = ext;
    p->user = user;
    p->budget = 4000000;
    p->rnd = 12345;
    p->mx = p->my = -1000;
    p->scale = 960.f / wf(h[2]);
    p->strcap = 4096;
    p->strtab = calloc(p->strcap, sizeof *p->strtab);
    p->stack_cap = 6144;
    p->stack = calloc((size_t)p->stack_cap, sizeof *p->stack);
    p->gc_at = 12000;
#define X(n) p->a.n = swfi_cstr(p, #n), p->a.n->keep = 1;
    SWF_ATOMS(X)
#undef X
    p->a.empty = swfi_cstr(p, "");
    p->a.empty->keep = 1;
    p->pObject = swfi_alloc_obj(p, sizeof(Obj), K_OBJ, NULL);
    p->pFunction = swfi_newobj(p);
    p->pArray = swfi_newobj(p);
    p->pString = swfi_newobj(p);
    p->pNumber = swfi_newobj(p);
    p->pBoolean = swfi_newobj(p);
    p->pMovieClip = swfi_newobj(p);
    p->pTextField = swfi_newobj(p);
    p->pTextFormat = swfi_newobj(p);
    p->pButton = swfi_newobj(p);
    p->global = swfi_newobj(p);
    p->listeners_key = &swfi_newarr(p)->o;
    p->listeners_mouse = &swfi_newarr(p)->o;
    p->listeners_sel = &swfi_newarr(p)->o;
    p->listeners_stage = &swfi_newarr(p)->o;
    p->classes = swfi_alloc_obj(p, sizeof(Obj), K_OBJ, NULL);
    p->callbacks = swfi_alloc_obj(p, sizeof(Obj), K_OBJ, NULL);
    p->focus = V_null();
    swfi_lib(p);
    Clip *r = swfi_alloc_obj(p, sizeof *r, K_CLIP, p->pMovieClip);
    p->root = r;
    r->kind = 2;
    r->ch = h[17];
    r->visible = r->playing = 1;
    r->m[0] = r->m[3] = 1;
    r->xs = r->ys = 100;
    for (int i = 0; i < 4; i++) r->mul[i] = 1;
    const u32 *in = PAK(p, h[10]);
    for (u32 i = 0; i < h[9]; i++) {
        p->ops = 0;
        swfi_run(p, r, PAK(p, in[i * 2]), in[i * 2 + 1]);
    }
    p->ops = 0;
    const u32 *sp = PAK(p, char_rec(p, r->ch)[1]);
    r->nframes = (u16)sp[0];
    r->frame = 0xFFFF;
    show_frame(p, r, 0);
    push_job(p, 1, r, 1, NULL, 0);
    swfi_drain(p);
    return p;
}
void swf_close(P *p) {
    if (!p) return;
    while (p->objs) {
        Obj *o = p->objs;
        p->objs = o->next;
        free(o->props);
        free(o->idx);
        if (o->kind == K_ARR) free(((Arr *)o)->v);
        if (o->kind == K_CLIP) {
            free(((Clip *)o)->kid);
            if (((Clip *)o)->tx) swfi_text_free(((Clip *)o)->tx);
        }
        free(o);
    }
    for (u32 i = 0; i < p->strcap; i++)
        while (p->strtab[i]) {
            Str *s = p->strtab[i];
            p->strtab[i] = s->next;
            free(s);
        }
    while (p->pools) {
        Pool *q = p->pools;
        p->pools = q->next;
        free(q->s);
        free(q);
    }
    free(p->strtab);
    free(p->stack);
    free(p->q[0]);
    free(p->q[1]);
    free(p->timer);
    free(p);
}
u32 swf_image_count(const P *p) { return p->h[13]; }
SwfImage swf_image(const P *p, u32 i) {
    const u32 *im = (const u32 *)PAK(p, p->h[14]) + i * 4;
    SwfImage r = {im[0], im[1], im[2], p->pak + im[3]};
    return r;
}
void *swf_user(P *p) { return p->user; }
SwfStats swf_stats(const P *p) {
    SwfStats s = {p->nobj, p->nstr, (u32)(p->heap >> 10), p->ops, p->quads, p->errors};
    return s;
}

/* ---- host values -------------------------------------------------------------------------------------------------- */
SwfVal swf_undef(void) { return V_undef(); }
SwfVal swf_num(double n) { return V_num(n); }
SwfVal swf_bool(int b) { return V_bool(b); }
SwfVal swf_string(P *p, const char *s) { return V_str(swfi_cstr(p, s ? s : "")); }
SwfVal swf_object(P *p) { return V_obj(swfi_newobj(p)); }
SwfVal swf_array(P *p) { return V_obj(&swfi_newarr(p)->o); }
void swf_push(P *p, Val a, Val v) { if (as_arr(a)) swfi_arr_push(p, as_arr(a), v); }
void swf_set(P *p, Val o, const char *n, Val v) { swfi_set(p, o, swfi_cstr(p, n), v); }
SwfVal swf_get(P *p, Val o, const char *n) { return swfi_get(p, o, swfi_cstr(p, n), NULL); }
SwfVal swf_path(P *p, const char *path) { return swfi_resolve(p, p->root, path); }
double swf_tonum(P *p, Val v) { return swfi_num(p, v); }
int swf_tobool(P *p, Val v) { return swfi_bool(p, v); }
const char *swf_tostr(P *p, Val v) { return swfi_tostr(p, v)->c; }
SwfVal swf_method(P *p, Val o, const char *n, int argc, const Val *argv) {
    p->ops = 0;
    Val r = swfi_callm(p, o, swfi_cstr(p, n), argc, argv);
    if (!p->depth) swfi_drain(p);
    return r;
}
SwfVal swf_call(P *p, const char *path, int argc, const Val *argv) {
    const char *dot = strrchr(path, '.');
    if (!dot) return swf_method(p, V_clip(p->root), path, argc, argv);
    char b[200];
    size_t n = (size_t)(dot - path);
    if (n >= sizeof b) return V_undef();
    memcpy(b, path, n);
    b[n] = 0;
    return swf_method(p, swfi_resolve(p, p->root, b), dot + 1, argc, argv);
}
SwfVal swf_func(P *p, SwfNative fn) {
    Func *f = swfi_alloc_obj(p, sizeof *f, K_FUNC, p->pFunction);
    f->host = fn;
    return V_obj(&f->o);
}
static Val callback(P *p, const char *cb, Val first, int argc, const Val *argv) {
    Prop *pr = swfi_own(p->callbacks, swfi_cstr(p, cb));
    Arr *a = pr ? as_arr(pr->v) : NULL;
    if (!a || a->n < 2 || !is_func(a->v[1])) return V_undef();
    static Val av[512]; /* one delivery at a time: swfi_call has copied them before any script runs */
    if (argc > 511) argc = 511;
    av[0] = first;
    for (int i = 0; i < argc; i++) av[i + 1] = argv[i];
    p->ops = 0;
    Val r = swfi_call(p, a->v[1].o, a->v[0], argc + 1, av, NULL);
    if (!p->depth) swfi_drain(p);
    return r;
}
SwfVal swf_delegate(P *p, const char *name, int argc, const Val *argv) { return callback(p, "call", swf_string(p, name), argc, argv); }
void swf_respond(P *p, Val id, int argc, const Val *argv) { callback(p, "respond", id, argc, argv); }
