/* Values, objects, garbage collection and the ActionScript 2 bytecode of Skyrim's interface movies. */
#include "swf_int.h"

/* ---- heap -------------------------------------------------------------------------------------------------------- */
static u32 hash_bytes(const char *s, size_t n) {
    u32 h = 2166136261u;
    for (size_t i = 0; i < n; i++) h = (h ^ (u8)s[i]) * 16777619u;
    return h;
}

Str *swfi_str(P *p, const char *s, size_t n) {
    u32 h = hash_bytes(s, n);
    for (Str *e = p->strtab[h & (p->strcap - 1)]; e; e = e->next)
        if (e->hash == h && e->len == n && !memcmp(e->c, s, n)) return e;
    if (p->nstr > p->strcap) {
        u32 nc = p->strcap * 2;
        Str **t = calloc(nc, sizeof *t);
        if (t) {
            for (u32 i = 0; i < p->strcap; i++)
                for (Str *e = p->strtab[i], *nx; e; e = nx) {
                    nx = e->next;
                    e->next = t[e->hash & (nc - 1)];
                    t[e->hash & (nc - 1)] = e;
                }
            free(p->strtab);
            p->strtab = t;
            p->strcap = nc;
        }
    }
    Str *e = malloc(sizeof *e + n);
    if (!e) return p->a.empty;
    e->hash = h;
    e->len = (u32)n;
    e->mark = e->keep = 0;
    memcpy(e->c, s, n);
    e->c[n] = 0;
    e->next = p->strtab[h & (p->strcap - 1)];
    p->strtab[h & (p->strcap - 1)] = e;
    p->nstr++;
    p->heap += sizeof *e + n;
    return e;
}
Str *swfi_cstr(P *p, const char *s) { return swfi_str(p, s, strlen(s)); }

void *swfi_alloc_obj(P *p, size_t size, int kind, Obj *proto) {
    Obj *o = calloc(1, size);
    if (!o) abort();
    o->kind = (u8)kind;
    o->proto = proto;
    o->next = p->objs;
    p->objs = o;
    p->nobj++;
    p->heap += size;
    return o;
}
Obj *swfi_newobj(P *p) { return swfi_alloc_obj(p, sizeof(Obj), K_OBJ, p->pObject); }
Arr *swfi_newarr(P *p) { return swfi_alloc_obj(p, sizeof(Arr), K_ARR, p->pArray); }
void swfi_arr_push(P *p, Arr *a, Val v) {
    if (a->n == a->cap) {
        u32 nc = a->cap ? a->cap * 2 : 8;
        Val *nv = realloc(a->v, nc * sizeof *nv);
        if (!nv) return;
        a->v = nv;
        a->cap = nc;
    }
    (void)p;
    a->v[a->n++] = v;
}
static void arr_resize(Arr *a, u32 n) {
    if (n > 100000) return;
    if (n > a->cap) {
        u32 nc = n + n / 2 + 4;
        Val *nv = realloc(a->v, nc * sizeof *nv);
        if (!nv) return;
        a->v = nv;
        a->cap = nc;
    }
    for (u32 i = a->n; i < n; i++) a->v[i] = V_undef();
    a->n = n;
}

static void free_obj(P *p, Obj *o) {
    free(o->props);
    free(o->idx);
    if (o->kind == K_ARR) free(((Arr *)o)->v);
    if (o->kind == K_CLIP) {
        Clip *c = (Clip *)o;
        free(c->kid);
        if (c->tx) swfi_text_free(c->tx);
        if (c->vec) swfi_vec_free(c->vec);
    }
    p->nobj--;
    free(o);
}

typedef struct { Obj **v; u32 n, cap; } MarkStack;
static void mark_obj(MarkStack *ms, Obj *o) {
    if (!o || o->mark) return;
    o->mark = 1;
    if (ms->n == ms->cap) {
        u32 nc = ms->cap ? ms->cap * 2 : 1024;
        Obj **nv = realloc(ms->v, nc * sizeof *nv);
        if (!nv) abort();
        ms->v = nv;
        ms->cap = nc;
    }
    ms->v[ms->n++] = o;
}
static void mark_val(MarkStack *ms, Val v) {
    if (v.t == SWF_STR) v.s->mark = 1;
    else if (v.t == SWF_OBJ) mark_obj(ms, v.o);
}

/* Only between scripts (nothing on the C stack holds a value). */
void swfi_gc(P *p) {
    MarkStack ms = {0};
    mark_obj(&ms, p->global);
    Obj *roots[] = {p->pObject, p->pFunction, p->pArray, p->pString, p->pNumber, p->pBoolean, p->pMovieClip, p->pTextField,
                    p->pTextFormat, p->pButton, &p->root->o, p->listeners_key, p->listeners_mouse, p->listeners_sel,
                    p->listeners_stage, p->classes, p->callbacks, p->hover ? &p->hover->o : NULL, p->press ? &p->press->o : NULL};
    for (size_t i = 0; i < sizeof roots / sizeof *roots; i++) mark_obj(&ms, roots[i]);
    for (int i = 0; i < 4; i++) mark_val(&ms, p->greg[i]);
    mark_val(&ms, p->focus);
    for (u32 i = 0; i < p->ntimer; i++) {
        mark_val(&ms, p->timer[i].obj);
        mark_val(&ms, p->timer[i].fn);
        for (int k = 0; k < p->timer[i].argc; k++) mark_val(&ms, p->timer[i].argv[k]);
    }
    for (int k = 0; k < 2; k++)
        for (u32 i = p->hq[k]; i < p->nq[k]; i++) mark_obj(&ms, &p->q[k][i].c->o);
    for (Pool *pl = p->pools; pl; pl = pl->next)
        for (u32 i = 0; i < pl->n; i++) pl->s[i]->mark = 1;
    while (ms.n) {
        Obj *o = ms.v[--ms.n];
        mark_obj(&ms, o->proto);
        for (u32 i = 0; i < o->n; i++) {
            Prop *pr = &o->props[i];
            if (!pr->k) continue;
            pr->k->mark = 1;
            mark_val(&ms, pr->v);
            mark_obj(&ms, pr->set);
        }
        switch (o->kind) {
        case K_FUNC: mark_obj(&ms, ((Func *)o)->scope); mark_obj(&ms, ((Func *)o)->clip); break;
        case K_ARR:
            for (u32 i = 0; i < ((Arr *)o)->n; i++) mark_val(&ms, ((Arr *)o)->v[i]);
            break;
        case K_SUPER: mark_val(&ms, ((Super *)o)->self); mark_obj(&ms, ((Super *)o)->home); break;
        case K_SCOPE: mark_obj(&ms, ((Scope *)o)->outer); break;
        case K_CLIP: {
            Clip *c = (Clip *)o;
            if (c->parent) mark_obj(&ms, &c->parent->o);
            if (c->mask) mark_obj(&ms, &c->mask->o);
            if (c->name) c->name->mark = 1;
            for (u32 i = 0; i < c->nkid; i++) mark_obj(&ms, &c->kid[i]->o);
            break;
        }
        default: break;
        }
    }
    free(ms.v);
    size_t heap = 0;
    for (Obj **pp = &p->objs; *pp;) {
        Obj *o = *pp;
        if (o->mark) {
            o->mark = 0;
            heap += 64 + o->cap * sizeof(Prop) + o->nidx * 2u + (o->kind == K_CLIP ? sizeof(Clip) : 0);
            pp = &o->next;
        } else {
            *pp = o->next;
            free_obj(p, o);
        }
    }
    for (u32 i = 0; i < p->strcap; i++)
        for (Str **pp = &p->strtab[i]; *pp;) {
            Str *s = *pp;
            if (s->mark || s->keep) {
                s->mark = 0;
                heap += sizeof *s + s->len;
                pp = &s->next;
            } else {
                *pp = s->next;
                p->nstr--;
                free(s);
            }
        }
    p->heap = heap;
    p->gc_at = p->nobj + p->nstr + 6000;
}

/* ---- properties --------------------------------------------------------------------------------------------------- */
static inline u32 str_slot(const Str *k, u32 mask) { return (k->hash ^ (k->hash >> 15)) & mask; }
static void reindex(Obj *o) {
    /* compact */
    u32 n = 0;
    for (u32 i = 0; i < o->n; i++)
        if (o->props[i].k) o->props[n++] = o->props[i];
    o->n = (u16)n;
    free(o->idx);
    o->idx = NULL;
    o->nidx = 0;
    if (n < 8) return;
    u32 sz = 16;
    while (sz < n * 2 + 8) sz *= 2;
    o->idx = malloc(sz * sizeof(u16));
    if (!o->idx) return;
    memset(o->idx, 0xFF, sz * sizeof(u16));
    o->nidx = (u16)sz;
    for (u32 i = 0; i < n; i++) {
        u32 s = str_slot(o->props[i].k, sz - 1);
        while (o->idx[s] != 0xFFFF) s = (s + 1) & (sz - 1);
        o->idx[s] = (u16)i;
    }
}
Prop *swfi_own(Obj *o, Str *k) {
    if (o->idx) {
        u32 m = o->nidx - 1u, s = str_slot(k, m);
        while (o->idx[s] != 0xFFFF) {
            Prop *pr = &o->props[o->idx[s]];
            if (pr->k == k) return pr;
            s = (s + 1) & m;
        }
        return NULL;
    }
    for (u32 i = 0; i < o->n; i++)
        if (o->props[i].k == k) return &o->props[i];
    return NULL;
}
static void func_proto(P *p, Obj *o) { /* a script function's prototype is made the first time it is looked at */
    Obj *pr = swfi_newobj(p);
    swfi_put(p, o, p->a.prototype, V_obj(pr), PF_DONTENUM);
    swfi_put(p, pr, p->a.constructor, V_obj(o), PF_DONTENUM);
}
Prop *swfi_find(Obj *o, Str *k, Obj **home) {
    for (int guard = 0; o && guard < 64; o = o->proto, guard++) {
        Prop *pr = swfi_own(o, k);
        if (pr) {
            if (home) *home = o;
            return pr;
        }
    }
    return NULL;
}
Prop *swfi_put(P *p, Obj *o, Str *k, Val v, u8 flags) {
    Prop *pr = swfi_own(o, k);
    if (pr) {
        pr->v = v;
        pr->flags = flags;
        return pr;
    }
    if (o->n == o->cap) {
        u32 nc = o->cap ? o->cap * 2 : 4;
        Prop *np = realloc(o->props, nc * sizeof *np);
        if (!np) abort();
        o->props = np;
        o->cap = (u16)nc;
        p->heap += nc * sizeof *np / 2;
    }
    pr = &o->props[o->n++];
    pr->k = k;
    pr->v = v;
    pr->set = NULL;
    pr->flags = flags;
    if (o->idx && o->n * 2u < o->nidx) {
        u32 m = o->nidx - 1u, s = str_slot(k, m);
        while (o->idx[s] != 0xFFFF) s = (s + 1) & m;
        o->idx[s] = (u16)(o->n - 1);
    } else if (o->n >= 8) {
        reindex(o);
        pr = swfi_own(o, k);
    }
    return pr;
}
void swfi_del(Obj *o, Str *k) {
    Prop *pr = swfi_own(o, k);
    if (!pr || (pr->flags & PF_DONTDEL)) return;
    u32 i = (u32)(pr - o->props);
    memmove(pr, pr + 1, (o->n - i - 1) * sizeof *pr);
    o->n--;
    reindex(o);
}

static int str_index(const Str *k, u32 *out) {
    if (!k->len || k->len > 9) return 0;
    u32 v = 0;
    for (u32 i = 0; i < k->len; i++) {
        if (k->c[i] < '0' || k->c[i] > '9') return 0;
        v = v * 10 + (u32)(k->c[i] - '0');
    }
    *out = v;
    return 1;
}

Val swfi_get(P *p, Val base, Str *k, Obj **home) {
    Obj *o = NULL;
    if (home) *home = NULL;
    switch (base.t) {
    case SWF_STR:
        if (k == p->a.length) {
            u32 n = 0;
            for (u32 i = 0; i < base.s->len; i++) n += ((u8)base.s->c[i] & 0xC0) != 0x80;
            return V_num(n);
        }
        o = p->pString;
        break;
    case SWF_NUM: o = p->pNumber; break;
    case SWF_BOOL: o = p->pBoolean; break;
    case SWF_OBJ: o = base.o; break;
    default: return V_undef();
    }
    if (base.t == SWF_OBJ) {
        if (o->kind == K_SUPER) o = ((Super *)o)->home ? ((Super *)o)->home->proto : NULL;
        else if (o->kind == K_CLIP) {
            if (((Clip *)o)->gone && k != p->a._name) return V_undef();
            Val v;
            if (swfi_clip_get(p, (Clip *)o, k, &v)) return v;
        } else if (o->kind == K_ARR) {
            Arr *a = (Arr *)o;
            u32 i;
            if (k == p->a.length) return V_num(a->n);
            if (str_index(k, &i)) return i < a->n ? a->v[i] : V_undef();
        } else if (o->kind == K_FUNC && k == p->a.prototype && !swfi_own(o, k) && ((Func *)o)->code)
            func_proto(p, o);
        if (k == p->a.__proto__) return V_obj(base.o->proto);
    }
    Prop *pr = o ? swfi_find(o, k, home) : NULL;
    if (!pr) {
        if (base.t == SWF_OBJ && base.o->kind == K_CLIP) {
            Clip *c = swfi_clip_child((Clip *)base.o, k);
            if (c) return V_clip(c);
        }
        return V_undef();
    }
    if (pr->flags & PF_ACC) {
        Obj *h = home ? *home : NULL;
        Val self = base.t == SWF_OBJ && base.o->kind == K_SUPER ? ((Super *)base.o)->self : base;
        return pr->v.t == SWF_OBJ ? swfi_call(p, pr->v.o, self, 0, NULL, h) : V_undef();
    }
    return pr->v;
}

void swfi_set(P *p, Val base, Str *k, Val v) {
    if (base.t != SWF_OBJ) return;
    Obj *o = base.o;
    if (o->kind == K_CLIP) {
        if (((Clip *)o)->gone) return;
        if (swfi_clip_set(p, (Clip *)o, k, v)) return;
    } else if (o->kind == K_ARR) {
        Arr *a = (Arr *)o;
        u32 i;
        if (k == p->a.length) {
            double n = swfi_num(p, v);
            arr_resize(a, n > 0 ? (u32)n : 0);
            return;
        }
        if (str_index(k, &i)) {
            if (i >= a->n) arr_resize(a, i + 1);
            if (i < a->n) a->v[i] = v;
            return;
        }
    }
    if (k == p->a.__proto__) {
        o->proto = v.t == SWF_OBJ ? v.o : NULL;
        return;
    }
    Obj *home;
    Prop *pr = swfi_find(o, k, &home);
    if (pr && (pr->flags & PF_ACC)) {
        if (pr->set) swfi_call(p, pr->set, base, 1, &v, home);
        return;
    }
    if (pr && home == o) {
        if (!(pr->flags & PF_RO)) pr->v = v;
        return;
    }
    swfi_put(p, o, k, v, 0);
    if (o->kind == K_CLIP && k == p->a.onEnterFrame) ((Clip *)o)->has_enter = 1;
}

static Val get_index(P *p, Val base, Val key) {
    if (key.t == SWF_NUM && base.t == SWF_OBJ && base.o->kind == K_ARR) {
        Arr *a = (Arr *)base.o;
        if (key.n >= 0 && key.n < a->n && key.n == floor(key.n)) return a->v[(u32)key.n];
        if (key.n >= 0) return V_undef();
    }
    return swfi_get(p, base, swfi_tostr(p, key), NULL);
}
static void set_index(P *p, Val base, Val key, Val v) {
    if (key.t == SWF_NUM && base.t == SWF_OBJ && base.o->kind == K_ARR && key.n >= 0 && key.n == floor(key.n)) {
        Arr *a = (Arr *)base.o;
        u32 i = (u32)key.n;
        if (i >= a->n) arr_resize(a, i + 1);
        if (i < a->n) a->v[i] = v;
        return;
    }
    swfi_set(p, base, swfi_tostr(p, key), v);
}

/* ---- conversions -------------------------------------------------------------------------------------------------- */
static Val to_prim(P *p, Val v) {
    if (v.t != SWF_OBJ || v.o->kind == K_CLIP) return v;
    Val f = swfi_get(p, v, p->a.valueOf, NULL);
    if (is_func(f)) {
        Val r = swfi_call(p, f.o, v, 0, NULL, NULL);
        if (r.t != SWF_OBJ) return r;
    }
    return V_str(swfi_tostr(p, v));
}
double swfi_num(P *p, Val v) {
    switch (v.t) {
    case SWF_NUM: return v.n;
    case SWF_BOOL: return v.b;
    case SWF_STR: {
        const char *s = v.s->c;
        while (*s == ' ' || *s == '\n' || *s == '\t') s++;
        if (!*s) return NAN;
        if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) return (double)strtoul(s + 2, NULL, 16);
        if ((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z')) return NAN;
        char *e;
        double d = strtod(s, &e);
        while (*e == ' ') e++;
        return *e ? NAN : d;
    }
    case SWF_OBJ: {
        if (v.o->kind == K_CLIP) return NAN;
        Val pr = to_prim(p, v);
        return pr.t == SWF_OBJ ? NAN : swfi_num(p, pr);
    }
    default: return NAN;
    }
}
s32 swfi_int(P *p, Val v) {
    double d = swfi_num(p, v);
    if (!isfinite(d)) return 0;
    if (d >= -2147483648.0 && d <= 2147483647.0) return (s32)d;
    d = fmod(trunc(d), 4294967296.0);
    if (d < 0) d += 4294967296.0;
    return (s32)(u32)d;
}
int swfi_bool(P *p, Val v) {
    (void)p;
    switch (v.t) {
    case SWF_BOOL: return v.b;
    case SWF_NUM: return v.n != 0 && !isnan(v.n);
    case SWF_STR: return v.s->len != 0;
    case SWF_OBJ: return !(v.o->kind == K_CLIP && ((Clip *)v.o)->gone);
    default: return 0;
    }
}
static Str *num_str(P *p, double n) {
    char b[40];
    if (isnan(n)) return swfi_cstr(p, "NaN");
    if (isinf(n)) return swfi_cstr(p, n > 0 ? "Infinity" : "-Infinity");
    if (n == floor(n) && fabs(n) < 1e15) snprintf(b, sizeof b, "%.0f", n == 0 ? 0.0 : n);
    else snprintf(b, sizeof b, "%.15g", n);
    return swfi_cstr(p, b);
}
Str *swfi_tostr(P *p, Val v) {
    switch (v.t) {
    case SWF_STR: return v.s;
    case SWF_NUM: return num_str(p, v.n);
    case SWF_BOOL: return swfi_cstr(p, v.b ? "true" : "false");
    case SWF_NULL: return swfi_cstr(p, "null");
    case SWF_OBJ: {
        if (v.o->kind == K_CLIP) {
            char b[256];
            swfi_path((Clip *)v.o, b, sizeof b);
            return swfi_cstr(p, b);
        }
        Val f = swfi_get(p, v, p->a.toString, NULL);
        if (is_func(f) && p->depth < 100) {
            Val r = swfi_call(p, f.o, v, 0, NULL, NULL);
            if (r.t != SWF_OBJ) return swfi_tostr(p, r);
        }
        return swfi_cstr(p, v.o->kind == K_FUNC ? "[type Function]" : "[object Object]");
    }
    default: return p->a.undefined;
    }
}
int swfi_equal(P *p, Val a, Val b, int strict) {
    if (a.t == b.t) {
        switch (a.t) {
        case SWF_NUM: return a.n == b.n;
        case SWF_BOOL: return a.b == b.b;
        case SWF_STR: return a.s == b.s;
        case SWF_OBJ: return a.o == b.o;
        default: return 1;
        }
    }
    if (strict) return 0;
    if (a.t <= SWF_NULL && b.t <= SWF_NULL) return 1;
    if (a.t <= SWF_NULL || b.t <= SWF_NULL) return 0;
    if (a.t == SWF_OBJ && b.t != SWF_OBJ) {
        a = to_prim(p, a);
        if (a.t == SWF_OBJ) return 0;
        return swfi_equal(p, a, b, 0);
    }
    if (b.t == SWF_OBJ) return swfi_equal(p, b, a, 0);
    return swfi_num(p, a) == swfi_num(p, b);
}
static Val add2(P *p, Val a, Val b) {
    if (a.t == SWF_NUM && b.t == SWF_NUM) return V_num(a.n + b.n);
    a = to_prim(p, a);
    b = to_prim(p, b);
    if (a.t == SWF_STR || b.t == SWF_STR || a.t == SWF_OBJ || b.t == SWF_OBJ) {
        Str *x = swfi_tostr(p, a), *y = swfi_tostr(p, b);
        char st[256], *t = x->len + y->len < sizeof st ? st : malloc(x->len + y->len + 1);
        if (!t) return V_str(x);
        memcpy(t, x->c, x->len);
        memcpy(t + x->len, y->c, y->len);
        Str *r = swfi_str(p, t, x->len + y->len);
        if (t != st) free(t);
        return V_str(r);
    }
    return V_num(swfi_num(p, a) + swfi_num(p, b));
}
static Val less2(P *p, Val a, Val b) {
    a = to_prim(p, a);
    b = to_prim(p, b);
    if (a.t == SWF_STR && b.t == SWF_STR) return V_bool(strcmp(a.s->c, b.s->c) < 0);
    double x = swfi_num(p, a), y = swfi_num(p, b);
    if (isnan(x) || isnan(y)) return V_undef();
    return V_bool(x < y);
}

/* ---- calls -------------------------------------------------------------------------------------------------------- */
Obj *swfi_native(P *p, Nat n) {
    Func *f = swfi_alloc_obj(p, sizeof *f, K_FUNC, p->pFunction);
    f->nat = n;
    return &f->o;
}

typedef struct Ctx {
    Val self;
    Obj *scope;   /* innermost activation, NULL at timeline level */
    Clip *clip;
    Obj *home;
    Pool *pool;
    Val *regs;
    u32 nregs;
} Ctx;
static Val run(P *p, const u8 *code, u32 len, Ctx *cx);

static Obj *make_super(P *p, Val self, Obj *home, const Obj *fo) {
    if (!home && self.t == SWF_OBJ) { /* called by value (apply, a listener, a timer): the class in self's chain that has it */
        int guard = 0;
        for (Obj *o = self.o; o && !home && guard < 64; o = o->proto, guard++)
            for (u32 i = 0; i < o->n && !home; i++)
                if (o->props[i].v.t == SWF_OBJ && o->props[i].v.o == fo) home = o;
        if (!home) home = self.o;
    }
    Super *s = swfi_alloc_obj(p, sizeof *s, K_SUPER, NULL);
    s->self = self;
    s->home = home;
    return &s->o;
}
static Val make_args(P *p, int argc, const Val *argv, Obj *callee) {
    Arr *a = swfi_newarr(p);
    for (int i = 0; i < argc; i++) swfi_arr_push(p, a, argv[i]);
    swfi_put(p, &a->o, p->a.callee, V_obj(callee), PF_DONTENUM);
    return V_obj(&a->o);
}

Val swfi_call(P *p, Obj *fo, Val self, int argc, const Val *argv, Obj *home) {
    if (!fo || fo->kind != K_FUNC) return V_undef();
    Func *f = (Func *)fo;
    if (f->host) return f->host(p, self, argc, argv);
    if (f->nat) return f->nat(p, self, argc, argv, fo);
    if (!f->code) return V_undef();
    if (p->depth > 120 || p->sp > p->stack_cap - 512) {
        p->errors++;
        return V_undef();
    }
    p->depth++;
    int base = p->sp;
    Ctx cx;
    memset(&cx, 0, sizeof cx);
    cx.self = self;
    cx.clip = f->clip ? (Clip *)f->clip : p->root;
    cx.home = home;
    cx.pool = f->pool;
    cx.scope = f->scope;
    Scope *act = NULL;
    if (f->need_act) {
        act = swfi_alloc_obj(p, sizeof *act, K_SCOPE, NULL);
        act->outer = f->scope;
        cx.scope = &act->o;
    }
    const u8 *q = f->params;
    if (f->f2) {
        cx.regs = p->stack + p->sp;
        cx.nregs = f->nregs;
        for (u32 i = 0; i < cx.nregs; i++) cx.regs[i] = V_undef();
        p->sp += (int)cx.nregs;
        u32 r = 1;
#define PRELOAD(v) do { Val vv = (v); if (r < cx.nregs) cx.regs[r] = vv; r++; } while (0)
        if (f->flags & 1) PRELOAD(self);
        if (f->flags & 4) PRELOAD(make_args(p, argc, argv, fo));
        else if (!(f->flags & 8) && act) swfi_put(p, &act->o, p->a.arguments, make_args(p, argc, argv, fo), 0);
        if (f->flags & 16) PRELOAD(V_obj(make_super(p, self, home, fo)));
        else if (!(f->flags & 32) && act) swfi_put(p, &act->o, p->a.super, V_obj(make_super(p, self, home, fo)), 0);
        if (f->flags & 64) PRELOAD(V_clip(p->root));
        if (f->flags & 128) PRELOAD(V_clip(cx.clip->parent ? cx.clip->parent : NULL));
        if (f->flags & 256) PRELOAD(V_obj(p->global));
#undef PRELOAD
        for (u32 i = 0; i < f->nparams; i++) {
            u8 reg = *q++;
            size_t n = strlen((const char *)q);
            Val v = (int)i < argc ? argv[i] : V_undef();
            if (reg) {
                if (reg < cx.nregs) cx.regs[reg] = v;
            } else if (act)
                swfi_put(p, &act->o, swfi_str(p, (const char *)q, n), v, 0);
            q += n + 1;
        }
    } else {
        for (u32 i = 0; i < f->nparams; i++) {
            size_t n = strlen((const char *)q);
            if (act) swfi_put(p, &act->o, swfi_str(p, (const char *)q, n), (int)i < argc ? argv[i] : V_undef(), 0);
            q += n + 1;
        }
        if (act) {
            swfi_put(p, &act->o, p->a.arguments, make_args(p, argc, argv, fo), 0);
            swfi_put(p, &act->o, p->a.super, V_obj(make_super(p, self, home, fo)), 0);
        }
    }
    Val r = run(p, f->code, f->len, &cx);
    p->sp = base;
    p->depth--;
    return r;
}

Val swfi_callm(P *p, Val base, Str *name, int argc, const Val *argv) {
    Obj *home = NULL;
    Val f = swfi_get(p, base, name, &home);
    if (!is_func(f)) return V_undef();
    return swfi_call(p, f.o, base, argc, argv, home);
}

Val swfi_construct(P *p, Obj *fn, int argc, const Val *argv) {
    if (!fn || fn->kind != K_FUNC) return V_undef();
    Func *f = (Func *)fn;
    Val pv = swfi_get(p, V_obj(fn), p->a.prototype, NULL);
    Obj *proto = pv.t == SWF_OBJ ? pv.o : p->pObject;
    if (f->nat) {
        Val r = f->nat(p, V_undef(), argc, argv, fn);
        if (r.t == SWF_OBJ) return r;
        Obj *o = swfi_newobj(p);
        o->proto = proto;
        return V_obj(o);
    }
    int arr = 0;
    for (Obj *o = proto; o; o = o->proto) arr |= o == p->pArray;
    Obj *o = arr ? &swfi_newarr(p)->o : swfi_newobj(p);
    o->proto = proto;
    Val self = V_obj(o);
    Val keep = p->greg[3];
    (void)keep;
    swfi_call(p, fn, self, argc, argv, proto);
    return self;
}

/* ---- variables ---------------------------------------------------------------------------------------------------- */
static Val get_var(P *p, Ctx *cx, Str *k, Obj **home, Val *owner) {
    if (home) *home = NULL;
    if (owner) *owner = V_undef();
    if (k == p->a.this) return cx->self.t == SWF_UNDEF && !cx->scope ? V_clip(cx->clip) : cx->self;
    if (k == p->a._global) return V_obj(p->global);
    if (k == p->a._root || k == p->a._level0) return V_clip(p->root);
    for (Obj *s = cx->scope; s; s = ((Scope *)s)->outer) {
        Prop *pr = swfi_own(s, k);
        if (pr) return pr->v;
    }
    Val cv = V_clip(cx->clip);
    if (cx->clip && !cx->clip->gone) {
        Val v = swfi_get(p, cv, k, home);
        if (v.t != SWF_UNDEF) {
            if (owner) *owner = cv;
            return v;
        }
    }
    Prop *pr = swfi_find(p->global, k, home);
    if (pr) return pr->flags & PF_ACC ? swfi_get(p, V_obj(p->global), k, NULL) : pr->v;
    if (strchr(k->c, '.') || strchr(k->c, ':') || strchr(k->c, '/')) return swfi_resolve(p, cx->clip, k->c);
    return V_undef();
}
static void set_var(P *p, Ctx *cx, Str *k, Val v) {
    for (Obj *s = cx->scope; s; s = ((Scope *)s)->outer) {
        Prop *pr = swfi_own(s, k);
        if (pr) {
            pr->v = v;
            return;
        }
    }
    const char *dot = strrchr(k->c, '.');
    if (dot) {
        char b[256];
        size_t n = (size_t)(dot - k->c);
        if (n < sizeof b) {
            memcpy(b, k->c, n);
            b[n] = 0;
            swfi_set(p, swfi_resolve(p, cx->clip, b), swfi_cstr(p, dot + 1), v);
        }
        return;
    }
    if (swfi_own(p->global, k) && cx->clip && !swfi_own(&cx->clip->o, k)) {
        swfi_set(p, V_obj(p->global), k, v);
        return;
    }
    swfi_set(p, V_clip(cx->clip), k, v);
}

Val swfi_resolve(P *p, Clip *base, const char *path) {
    Val v = V_clip(base ? base : p->root);
    int first = 1;
    while (*path) {
        size_t n = strcspn(path, "./:");
        if (n) {
            Str *k = swfi_str(p, path, n);
            if (first && (k == p->a._root || k == p->a._level0)) v = V_clip(p->root);
            else if (first && k == p->a._global) v = V_obj(p->global);
            else if (first && k == p->a.this) v = V_clip(base);
            else if (n == 2 && path[0] == '.' && path[1] == '.') v = swfi_get(p, v, p->a._parent, NULL);
            else {
                Val nx = swfi_get(p, v, k, NULL);
                if (first && nx.t == SWF_UNDEF) nx = swfi_get(p, V_obj(p->global), k, NULL);
                v = nx;
            }
            first = 0;
        } else if (path[0] == '/' && first) {
            v = V_clip(p->root);
            first = 0;
        }
        path += n;
        if (*path) path++;
    }
    return v;
}

/* ---- interpreter -------------------------------------------------------------------------------------------------- */
static inline u16 rd16(const u8 *c) { return (u16)(c[0] | c[1] << 8); }

static Pool *get_pool(P *p, const u8 *at, u32 len) {
    for (Pool *pl = p->pools; pl; pl = pl->next)
        if (pl->at == at) return pl;
    Pool *pl = calloc(1, sizeof *pl);
    u32 n = rd16(at);
    pl->at = at;
    pl->s = calloc(n + 1, sizeof *pl->s);
    const u8 *q = at + 2, *end = at + len;
    for (u32 i = 0; i < n; i++) {
        size_t l = q < end ? strnlen((const char *)q, (size_t)(end - q)) : 0;
        pl->s[i] = swfi_str(p, q < end ? (const char *)q : "", l);
        pl->s[i]->keep = 1;
        q += l + 1;
    }
    pl->n = n;
    pl->next = p->pools;
    p->pools = pl;
    return pl;
}

/* Does the body need a named activation (locals by name, inner functions, unpreloaded arguments / super)? */
static int needs_act(const u8 *c, u32 len) {
    for (u32 i = 0; i < len;) {
        u8 op = c[i++];
        u32 n = 0;
        if (op >= 0x80) {
            if (i + 2 > len) break;
            n = rd16(c + i);
            i += 2;
        }
        if (op == 0x3c || op == 0x41 || op == 0x8e || op == 0x9b || op == 0x94) return 1;
        i += n;
    }
    return 0;
}
static Func *def_func(P *p, Ctx *cx, const u8 *d, u32 dlen, int f2, const u8 *body, Str **name) {
    Func *f = swfi_alloc_obj(p, sizeof *f, K_FUNC, p->pFunction);
    const u8 *q = d;
    size_t nl = strlen((const char *)q);
    *name = nl ? swfi_str(p, (const char *)q, nl) : NULL;
    q += nl + 1;
    f->nparams = rd16(q);
    q += 2;
    if (f2) {
        f->nregs = *q++;
        f->flags = rd16(q);
        q += 2;
    }
    f->f2 = (u8)f2;
    f->params = q;
    int named = 0;
    for (u32 i = 0; i < f->nparams; i++) {
        if (f2 && !*q++) named = 1;
        q += strlen((const char *)q) + 1;
    }
    f->len = rd16(q);
    f->code = body;
    f->pool = cx->pool;
    f->scope = cx->scope;
    f->clip = cx->clip ? &cx->clip->o : NULL;
    f->need_act = (u8)(named || !f2 || needs_act(f->code, f->len));
    (void)dlen;
    return f;
}

/* `x instanceof F` */
static int instance_of(P *p, Val v, Val fn) {
    if (v.t != SWF_OBJ || fn.t != SWF_OBJ) return 0;
    Val pr = swfi_get(p, fn, p->a.prototype, NULL);
    if (pr.t != SWF_OBJ) return 0;
    Obj *o = v.o->proto;
    for (int g = 0; o && g < 64; o = o->proto, g++)
        if (o == pr.o) return 1;
    return 0;
}

static void enumerate(P *p, Val v) {
#define PUSHV(x) do { if (p->sp < p->stack_cap - 4) p->stack[p->sp++] = (x); } while (0)
    PUSHV(V_null());
    if (v.t != SWF_OBJ) return;
    for (Obj *o = v.o->proto; o; o = o->proto)
        for (u32 i = 0; i < o->n; i++)
            if (o->props[i].k && !(o->props[i].flags & PF_DONTENUM) && !swfi_own(v.o, o->props[i].k)) PUSHV(V_str(o->props[i].k));
    if (v.o->kind == K_ARR)
        for (u32 i = 0; i < ((Arr *)v.o)->n; i++) PUSHV(V_str(num_str(p, i)));
    if (v.o->kind == K_CLIP)
        for (u32 i = 0; i < ((Clip *)v.o)->nkid; i++)
            if (((Clip *)v.o)->kid[i]->name) PUSHV(V_str(((Clip *)v.o)->kid[i]->name));
    for (u32 i = 0; i < v.o->n; i++)
        if (v.o->props[i].k && !(v.o->props[i].flags & PF_DONTENUM)) PUSHV(V_str(v.o->props[i].k));
#undef PUSHV
}

/* super(...) and super.method(...) */
static Val call_super(P *p, Super *s, Str *name, int argc, const Val *argv) {
    if (!name) {
        if (!s->home) return V_undef();
        Prop *c = swfi_find(s->home, p->a.__constructor__, NULL);
        if (!c || !is_func(c->v)) return V_undef();
        Func *f = (Func *)c->v.o;
        Val pv = swfi_get(p, c->v, p->a.prototype, NULL);
        if (f->nat) return V_undef(); /* the object already exists */
        return swfi_call(p, c->v.o, s->self, argc, argv, pv.t == SWF_OBJ ? pv.o : NULL);
    }
    Obj *home = NULL;
    Prop *m = s->home ? swfi_find(s->home->proto, name, &home) : NULL;
    if (!m || !is_func(m->v)) return V_undef();
    return swfi_call(p, m->v.o, s->self, argc, argv, home);
}

static Val run(P *p, const u8 *code, u32 len, Ctx *cx) {
    const int base = p->sp;
    Val *st = p->stack;
    const u32 room = (u32)p->stack_cap - 64;
    u32 pc = 0;
#define POP() (p->sp > base ? st[--p->sp] : V_undef())
#define PUSH(x) do { Val _v = (x); if ((u32)p->sp < room) st[p->sp++] = _v; } while (0)
#define CLIPOP(body) do { Clip *c = cx->clip; if (c && !c->gone) { body; } } while (0)
    while (pc < len) {
        if (++p->ops > p->budget) {
            if (p->ops == p->budget + 1) p->errors++;
            break;
        }
        u8 op = code[pc++];
        const u8 *d = code + pc;
        u32 n = 0;
        if (op >= 0x80) {
            n = rd16(d);
            d += 2;
            pc += 2 + n;
        }
        switch (op) {
        case 0x00: goto done;
        case 0x96: {
            const u8 *e = d + n;
            while (d < e) {
                u8 t = *d++;
                switch (t) {
                case 0: {
                    size_t l = strlen((const char *)d);
                    PUSH(V_str(swfi_str(p, (const char *)d, l)));
                    d += l + 1;
                    break;
                }
                case 1: { float f; memcpy(&f, d, 4); d += 4; PUSH(V_num(f)); break; }
                case 2: PUSH(V_null()); break;
                case 3: PUSH(V_undef()); break;
                case 4: {
                    u32 r = *d++;
                    PUSH(cx->regs ? (r < cx->nregs ? cx->regs[r] : V_undef()) : r < 4 ? p->greg[r] : V_undef());
                    break;
                }
                case 5: PUSH(V_bool(*d++)); break;
                case 6: {
                    u8 b[8];
                    memcpy(b, d + 4, 4);
                    memcpy(b + 4, d, 4);
                    double v;
                    memcpy(&v, b, 8);
                    d += 8;
                    PUSH(V_num(v));
                    break;
                }
                case 7: { s32 v; memcpy(&v, d, 4); d += 4; PUSH(V_num(v)); break; }
                case 8: case 9: {
                    u32 i = *d++;
                    if (t == 9) i |= (u32)*d++ << 8;
                    PUSH(cx->pool && i < cx->pool->n ? V_str(cx->pool->s[i]) : V_undef());
                    break;
                }
                default: d = e; break;
                }
            }
            break;
        }
        case 0x88: cx->pool = get_pool(p, d, n); break;
        case 0x17: (void)POP(); break;
        case 0x4c: { Val v = POP(); PUSH(v); PUSH(v); break; }
        case 0x4d: { Val a = POP(), b = POP(); PUSH(a); PUSH(b); break; }
        case 0x87: {
            u32 r = *d;
            Val v = p->sp > base ? st[p->sp - 1] : V_undef();
            if (cx->regs) { if (r < cx->nregs) cx->regs[r] = v; }
            else if (r < 4) p->greg[r] = v;
            break;
        }
        case 0x1c: { Val k = POP(); PUSH(get_var(p, cx, swfi_tostr(p, k), NULL, NULL)); break; }
        case 0x1d: { Val v = POP(), k = POP(); set_var(p, cx, swfi_tostr(p, k), v); break; }
        case 0x3c: case 0x41: {
            Val v = op == 0x3c ? POP() : V_undef();
            Str *k = swfi_tostr(p, POP());
            if (cx->scope) {
                Prop *pr = swfi_own(cx->scope, k);
                if (!pr || op == 0x3c) swfi_put(p, cx->scope, k, v, 0);
            } else if (op == 0x3c || swfi_get(p, V_clip(cx->clip), k, NULL).t == SWF_UNDEF)
                swfi_set(p, V_clip(cx->clip), k, v);
            break;
        }
        case 0x4e: { Val k = POP(), o = POP(); PUSH(get_index(p, o, k)); break; }
        case 0x4f: { Val v = POP(), k = POP(), o = POP(); set_index(p, o, k, v); break; }
        case 0x3a: {
            Val k = POP(), o = POP();
            int ok = 0;
            if (o.t == SWF_OBJ) { Str *s = swfi_tostr(p, k); ok = swfi_own(o.o, s) != NULL; swfi_del(o.o, s); }
            PUSH(V_bool(ok));
            break;
        }
        case 0x3b: {
            Str *k = swfi_tostr(p, POP());
            for (Obj *s = cx->scope; s; s = ((Scope *)s)->outer) swfi_del(s, k);
            if (cx->clip) swfi_del(&cx->clip->o, k);
            PUSH(V_bool(1));
            break;
        }
        case 0x0a: case 0x47: { Val b = POP(), a = POP(); PUSH(op == 0x47 ? add2(p, a, b) : V_num(swfi_num(p, a) + swfi_num(p, b))); break; }
        case 0x0b: { double b = swfi_num(p, POP()), a = swfi_num(p, POP()); PUSH(V_num(a - b)); break; }
        case 0x0c: { double b = swfi_num(p, POP()), a = swfi_num(p, POP()); PUSH(V_num(a * b)); break; }
        case 0x0d: { double b = swfi_num(p, POP()), a = swfi_num(p, POP()); PUSH(V_num(a / b)); break; }
        case 0x3f: { double b = swfi_num(p, POP()), a = swfi_num(p, POP()); PUSH(V_num(fmod(a, b))); break; }
        case 0x50: PUSH(V_num(swfi_num(p, POP()) + 1)); break;
        case 0x51: PUSH(V_num(swfi_num(p, POP()) - 1)); break;
        case 0x60: { s32 b = swfi_int(p, POP()), a = swfi_int(p, POP()); PUSH(V_num(a & b)); break; }
        case 0x61: { s32 b = swfi_int(p, POP()), a = swfi_int(p, POP()); PUSH(V_num(a | b)); break; }
        case 0x62: { s32 b = swfi_int(p, POP()), a = swfi_int(p, POP()); PUSH(V_num(a ^ b)); break; }
        case 0x63: { s32 b = swfi_int(p, POP()), a = swfi_int(p, POP()); PUSH(V_num((s32)((u32)a << (b & 31)))); break; }
        case 0x64: { s32 b = swfi_int(p, POP()), a = swfi_int(p, POP()); PUSH(V_num(a >> (b & 31))); break; }
        case 0x65: { s32 b = swfi_int(p, POP()), a = swfi_int(p, POP()); PUSH(V_num((double)((u32)a >> (b & 31)))); break; }
        case 0x0e: { double b = swfi_num(p, POP()), a = swfi_num(p, POP()); PUSH(V_bool(a == b)); break; }
        case 0x0f: { double b = swfi_num(p, POP()), a = swfi_num(p, POP()); PUSH(V_bool(a < b)); break; }
        case 0x49: { Val b = POP(), a = POP(); PUSH(V_bool(swfi_equal(p, a, b, 0))); break; }
        case 0x66: { Val b = POP(), a = POP(); PUSH(V_bool(swfi_equal(p, a, b, 1))); break; }
        case 0x48: { Val b = POP(), a = POP(); PUSH(less2(p, a, b)); break; }
        case 0x67: { Val b = POP(), a = POP(); PUSH(less2(p, b, a)); break; }
        case 0x13: { Str *b = swfi_tostr(p, POP()), *a = swfi_tostr(p, POP()); PUSH(V_bool(a == b)); break; }
        case 0x29: { Str *b = swfi_tostr(p, POP()), *a = swfi_tostr(p, POP()); PUSH(V_bool(strcmp(a->c, b->c) < 0)); break; }
        case 0x68: { Str *b = swfi_tostr(p, POP()), *a = swfi_tostr(p, POP()); PUSH(V_bool(strcmp(a->c, b->c) > 0)); break; }
        case 0x21: { Str *b = swfi_tostr(p, POP()), *a = swfi_tostr(p, POP()); PUSH(add2(p, V_str(a), V_str(b))); break; }
        case 0x10: { int b = swfi_bool(p, POP()), a = swfi_bool(p, POP()); PUSH(V_bool(a && b)); break; }
        case 0x11: { int b = swfi_bool(p, POP()), a = swfi_bool(p, POP()); PUSH(V_bool(a || b)); break; }
        case 0x12: PUSH(V_bool(!swfi_bool(p, POP()))); break;
        case 0x18: PUSH(V_num(trunc(swfi_num(p, POP())))); break;
        case 0x4a: PUSH(V_num(swfi_num(p, POP()))); break;
        case 0x4b: PUSH(V_str(swfi_tostr(p, POP()))); break;
        case 0x14: {
            Str *s = swfi_tostr(p, POP());
            u32 n = 0;
            for (u32 i = 0; i < s->len; i++) n += ((u8)s->c[i] & 0xC0) != 0x80;
            PUSH(V_num(n));
            break;
        }
        case 0x30: { s32 m = swfi_int(p, POP()); p->rnd = p->rnd * 1103515245u + 12345u; PUSH(V_num(m > 0 ? (p->rnd >> 8) % (u32)m : 0)); break; }
        case 0x34: PUSH(V_num(floor(p->now * 1000))); break;
        case 0x26: {
            Val v = POP();
            if (getenv("OSK_SWF_TRACE")) fprintf(stderr, "[swf trace] %s\n", swfi_tostr(p, v)->c);
            break;
        }
        case 0x32: { s32 c = swfi_int(p, POP()); char s[2] = {(char)c, 0}; PUSH(V_str(swfi_cstr(p, s))); break; }
        case 0x33: { Str *s = swfi_tostr(p, POP()); PUSH(V_num((u8)s->c[0])); break; }
        case 0x44: {
            Val v = POP();
            const char *t = "undefined";
            switch (v.t) {
            case SWF_NULL: t = "null"; break;
            case SWF_BOOL: t = "boolean"; break;
            case SWF_NUM: t = "number"; break;
            case SWF_STR: t = "string"; break;
            case SWF_OBJ: t = v.o->kind == K_FUNC ? "function" : v.o->kind == K_CLIP && ((Clip *)v.o)->kind == 2 ? "movieclip" : "object"; break;
            default: break;
            }
            PUSH(V_str(swfi_cstr(p, t)));
            break;
        }
        case 0x45: {
            Val v = POP();
            PUSH(as_clip(v) ? V_str(swfi_tostr(p, v)) : V_undef());
            break;
        }
        case 0x46: { Val v = get_var(p, cx, swfi_tostr(p, POP()), NULL, NULL); enumerate(p, v); break; }
        case 0x55: { Val v = POP(); enumerate(p, v); break; }
        case 0x42: {
            s32 c = swfi_int(p, POP());
            Arr *a = swfi_newarr(p);
            for (s32 i = 0; i < c; i++) swfi_arr_push(p, a, POP());
            PUSH(V_obj(&a->o));
            break;
        }
        case 0x43: {
            s32 c = swfi_int(p, POP());
            Obj *o = swfi_newobj(p);
            for (s32 i = 0; i < c; i++) {
                Val v = POP();
                Str *k = swfi_tostr(p, POP());
                swfi_put(p, o, k, v, 0);
            }
            PUSH(V_obj(o));
            break;
        }
        case 0x3d: case 0x52: case 0x53: case 0x40: {
            Val name = POP(), obj = V_undef();
            if (op == 0x52 || op == 0x53) obj = POP();
            s32 argc = swfi_int(p, POP());
            if (argc < 0) argc = 0;
            if (argc > p->sp - base) argc = p->sp - base;
            /* arguments sit first-on-top; hand them over in order */
            Val *args = st + p->sp - argc;
            for (s32 i = 0; i < argc / 2; i++) {
                Val t = args[i];
                args[i] = args[argc - 1 - i];
                args[argc - 1 - i] = t;
            }
            Val r = V_undef();
            Str *k = name.t == SWF_UNDEF ? NULL : swfi_tostr(p, name);
            if (k && !k->len) k = NULL;
            Obj *home = NULL;
            if (op == 0x3d) {
                Val owner;
                Val f = k ? get_var(p, cx, k, &home, &owner) : V_undef();
                if (f.t == SWF_OBJ && f.o->kind == K_SUPER) r = call_super(p, (Super *)f.o, NULL, argc, args);
                else if (is_func(f)) r = swfi_call(p, f.o, owner, argc, args, home);
            } else if (op == 0x40) {
                Val f = k ? get_var(p, cx, k, NULL, NULL) : V_undef();
                if (is_func(f)) r = swfi_construct(p, f.o, argc, args);
            } else if (op == 0x53) {
                Val f = k ? swfi_get(p, obj, k, NULL) : obj;
                if (is_func(f)) r = swfi_construct(p, f.o, argc, args);
            } else if (obj.t == SWF_OBJ && obj.o->kind == K_SUPER) {
                r = call_super(p, (Super *)obj.o, k, argc, args);
            } else if (!k) {
                if (is_func(obj)) r = swfi_call(p, obj.o, cx->self, argc, args, NULL);
            } else {
                Val f = swfi_get(p, obj, k, &home);
                if (is_func(f)) r = swfi_call(p, f.o, obj, argc, args, home);
                else if (getenv("OSK_SWF_MISS") && obj.t != SWF_UNDEF)
                    fprintf(stderr, "[swf] no method %s on %s\n", k->c, swfi_tostr(p, obj)->c);
            }
            p->sp = (int)(args - st);
            PUSH(r);
            break;
        }
        case 0x3e: {
            Val r = POP();
            p->sp = base;
            return r;
        }
        case 0x54: { Val f = POP(), v = POP(); PUSH(V_bool(instance_of(p, v, f))); break; }
        case 0x2b: { Val v = POP(), f = POP(); PUSH(instance_of(p, v, f) ? v : V_null()); break; }
        case 0x2c: { POP(); s32 c = swfi_int(p, POP()); while (c-- > 0) POP(); break; }
        case 0x69: {
            Val sup = POP(), sub = POP();
            if (is_func(sup) && is_func(sub)) {
                Val spv = swfi_get(p, sup, p->a.prototype, NULL);
                Obj *pr = swfi_newobj(p);
                pr->proto = spv.t == SWF_OBJ ? spv.o : p->pObject;
                swfi_put(p, pr, p->a.__constructor__, sup, PF_DONTENUM);
                swfi_put(p, sub.o, p->a.prototype, V_obj(pr), PF_DONTENUM);
            }
            break;
        }
        case 0x8e: case 0x9b: {
            Str *nm;
            Func *f = def_func(p, cx, d, n, op == 0x8e, code + pc, &nm);
            pc += f->len;
            if (nm) {
                if (cx->scope) swfi_put(p, cx->scope, nm, V_obj(&f->o), 0);
                else swfi_set(p, V_clip(cx->clip), nm, V_obj(&f->o));
            } else
                PUSH(V_obj(&f->o));
            break;
        }
        case 0x99: { s32 t = (s32)pc + (s16)rd16(d); pc = t < 0 ? len : (u32)t; break; }
        case 0x9d: {
            if (swfi_bool(p, POP())) {
                s32 t = (s32)pc + (s16)rd16(d);
                pc = t < 0 ? len : (u32)t;
            }
            break;
        }
        case 0x04: CLIPOP(swfi_goto(p, c, c->frame + 1); c->playing = 0); break;
        case 0x05: CLIPOP(swfi_goto(p, c, c->frame - 1); c->playing = 0); break;
        case 0x06: CLIPOP(c->playing = 1); break;
        case 0x07: CLIPOP(c->playing = 0); break;
        case 0x81: CLIPOP(c->playing = 0; swfi_goto(p, c, rd16(d))); break;
        case 0x8c: CLIPOP(c->playing = 0; swfi_goto(p, c, swfi_label(p, c, V_str(swfi_cstr(p, (const char *)d))))); break;
        case 0x9f: { Val v = POP(); CLIPOP(c->playing = d[0] & 1; swfi_goto(p, c, swfi_label(p, c, v))); break; }
        case 0x8b: case 0x20: {
            Val t = op == 0x20 ? POP() : V_str(swfi_cstr(p, (const char *)d));
            Clip *c = as_clip(t);
            if (!c && t.t == SWF_STR) c = t.s->len ? as_clip(swfi_resolve(p, cx->clip, t.s->c)) : NULL;
            cx->clip = c ? c : as_clip(cx->self) ? as_clip(cx->self) : p->root;
            break;
        }
        case 0x22: case 0x23: {
            static const char *const names[] = {"_x", "_y", "_xscale", "_yscale", "_currentframe", "_totalframes", "_alpha", "_visible",
                                                "_width", "_height", "_rotation", "_target", "_framesloaded", "_name", "_droptarget",
                                                "_url", "_highquality", "_focusrect", "_soundbuftime", "_quality", "_xmouse", "_ymouse"};
            Val v = op == 0x23 ? POP() : V_undef();
            s32 i = swfi_int(p, POP());
            Val t = POP();
            Clip *c = as_clip(t);
            if (!c && t.t == SWF_STR) c = t.s->len ? as_clip(swfi_resolve(p, cx->clip, t.s->c)) : cx->clip;
            if (i >= 0 && i < 22 && c) {
                Str *k = swfi_cstr(p, names[i]);
                if (op == 0x23) swfi_set(p, V_clip(c), k, v);
                else PUSH(swfi_get(p, V_clip(c), k, NULL));
            } else if (op == 0x22) PUSH(V_undef());
            break;
        }
        case 0x24: POP(); POP(); POP(); break;
        case 0x25: { Val t = POP(); Clip *c = as_clip(t); if (c) swfi_remove(p, c); break; }
        case 0x27: case 0x28: POP(); if (op == 0x27) { POP(); if (swfi_bool(p, POP())) { POP(); POP(); POP(); POP(); } } break;
        case 0x83: case 0x8a: case 0x09: break;
        case 0x9a: POP(); POP(); break;
        default:
            p->errors++;
            if (getenv("OSK_SWF_MISS")) fprintf(stderr, "[swf] op %02x\n", op);
            break;
        }
    }
done:
    p->sp = base;
    return V_undef();
}

void swfi_run(P *p, Clip *c, const u8 *code, u32 len) {
    Ctx cx;
    memset(&cx, 0, sizeof cx);
    cx.self = V_clip(c);
    cx.clip = c;
    p->depth++;
    run(p, code, len, &cx);
    p->depth--;
}
