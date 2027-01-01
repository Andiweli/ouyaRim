/* What the forms (beast.c, vlord.c) have in common. Included by both, after kEvents, CLIP_LEN and CLIP_LOOPS. */
static void put(OskBeastPose *p, u32 clip, int upper, f32 t, f32 w) {
    if (w <= 0.004f || p->n >= OSK_BEAST_LAYERS) return;
    OskBeastLayer *l = &p->l[p->n++];
    l->clip = (u8)clip, l->upper = (u8)upper, l->t = t, l->w = w;
}
static f32 clampf(f32 v, f32 lo, f32 hi) { return v < lo ? lo : v > hi ? hi : v; }
/* When a clip says `kind` for the first time; -1: never. */
static f32 when(u32 clip, u32 kind) {
    for (u32 i = 0; i < OSK_ARRAY_COUNT(kEvents); i++)
        if (kEvents[i].clip == clip && kEvents[i].kind == kind) return kEvents[i].t;
    return -1.f;
}
/* What a clip says from t0 (not itself, but for 0) to t1, seconds of the clip; it goes round every `len`, or once (len 0). */
static void say(u32 clip, f32 t0, f32 t1, f32 len, OskBeastEventFn fn, void *user) {
    for (u32 i = 0; fn && i < OSK_ARRAY_COUNT(kEvents); i++) {
        const ClipEvent *e = &kEvents[i];
        if (e->clip != clip || e->kind > K_BITE) continue;
        for (f32 t = e->t; t <= t1; t += len) {
            if (t > t0) fn(user, e->kind, e->name);
            if (len <= 0.f) break;
        }
    }
}

/* ---- directions: 0 ahead, clockwise in eighths */
static f32 direction(const f32 v[2]) {
    f32 d = atan2f(v[0], v[1]) / 6.2831853f;
    return d < 0.f ? d + 1.f : d;
}
static u32 quarter(const f32 v[2]) { return (u32)(direction(v) * 4.f + 0.5f) & 3u; }
/* first: the clip that goes ahead; the seven others follow clockwise. Returns the heavier one. */
static u32 eighths(OskBeastPose *p, u32 first, const f32 v[2], f32 t, f32 w) {
    const f32 d = direction(v) * 8.f, k = d - floorf(d);
    const u32 a = (u32)d & 7u, z = (a + 1u) & 7u;
    put(p, first + a, 0, t, w * (1.f - k));
    put(p, first + z, 0, t, w * k);
    return first + (k > 0.5f ? z : a);
}
static void steps(OskBeast *b, u32 clip, f32 ph0, OskBeastEventFn fn, void *user) {
    const f32 len = CLIP_LEN(clip);
    say(clip, ph0 * len, b->phase * len, len, fn, user);
    b->phase -= floorf(b->phase);
}

static void leave(OskBeast *b, u32 to, f32 seconds) { /* as it is posed now, into the next state */
    const u8 was = b->state;
    b->from.n = 0;
    for (u32 i = 0; i < b->pose.n; i++) if (!b->pose.l[i].upper) b->from.l[b->from.n++] = b->pose.l[i];
    while (b->from.n > 4) { /* the light ones first to go */
        u32 m = 0;
        for (u32 i = 1; i < b->from.n; i++) if (b->from.l[i].w < b->from.l[m].w) m = i;
        b->from.l[m] = b->from.l[--b->from.n];
    }
    f32 sum = 0.f, up = 0.f;
    for (u32 i = 0; i < b->from.n; i++) sum += b->from.l[i].w;
    for (u32 i = 0; i < b->from.n && sum > 0.f; i++) b->from.l[i].w /= sum;
    for (u32 i = 0; i < b->pose.n && !up; i++) if (b->pose.l[i].upper) up = b->pose.l[i].w, b->from.l[b->from.n++] = b->pose.l[i];
    b->fade = seconds > 0.f && b->from.n ? 0.f : 1.f;
    b->fade_s = seconds;
    if (to == OSK_BEAST_ST_MOVE && was != OSK_BEAST_ST_SPRINT) b->phase = 0.f;
    b->state = (u8)to;
    b->t = 0.f, b->rate = 1.f;
    if (to != OSK_BEAST_ST_ATTACK) b->attack = OSK_BEAST_ATK_NONE;
}
static void plays(OskBeast *b, u32 clip) { b->clip = (u8)clip, b->stops = 0; }
/* What is left behind goes on meanwhile. */
static void fades(OskBeast *b, f32 dt) {
    if (b->fade < 1.f) {
        b->fade = fminf(b->fade + dt / b->fade_s, 1.f);
        for (u32 i = 0; i < b->from.n; i++) { /* what is left behind goes on meanwhile */
            OskBeastLayer *l = &b->from.l[i];
            const f32 len = CLIP_LEN(l->clip);
            l->t += dt;
            if (l->t > len) l->t = CLIP_LOOPS(l->clip) ? fmodf(l->t, len) : len;
        }
    }
}
/* The state's own pose and what is left of the last one, as one. */
static void mixes(OskBeast *b, OskBeastPose *p) {
    if (b->fade < 1.f) {
        const f32 s = b->fade * b->fade * (3.f - 2.f * b->fade);
        for (u32 i = 0; i < p->n; i++) p->l[i].w *= s;
        for (u32 i = 0; i < b->from.n; i++) put(p, b->from.l[i].clip, b->from.l[i].upper, b->from.l[i].t, b->from.l[i].w * (1.f - s));
    }
    f32 sum = 0.f;
    for (u32 i = 0; i < p->n; i++) sum += p->l[i].upper ? 0.f : p->l[i].w;
    for (u32 i = 0; i < p->n && sum > 0.f; i++) if (!p->l[i].upper) p->l[i].w /= sum;
    if (sum > 0.f) b->pose = *p;
}
