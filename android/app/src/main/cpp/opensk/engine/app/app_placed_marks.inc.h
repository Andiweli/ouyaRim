/* The marks an editor laid on the ground and walls (osk/placed_marks.h), part of app.c: old blood, burns, giants' paintings,
 * shadowmarks. The nearest ones lie in the pool of decals (gfx.h) under their ref's form id until they are far again. The converter
 * cut the triangles they lie on; one without is laid by rays along the way its picture is thrown, and ends where nothing is. */
#include <osk/placed_marks.h>

#define PMARKS_LIVE 48u    /* of the pool's OSK_GFX_MAX_DECALS */
#define PMARKS_NEAR 2600.f
#define PMARKS_FAR 2900.f  /* one that lies stays to here */
#define PMARKS_AT_ONCE 2u  /* laid in a frame: nine rays each */
#define PMARKS_TRIES 30u   /* looks (0.4 s) for a surface that may still be read, then it is left until he comes again */
static struct {
    void *payload;
    const OskMarkType *type;
    const OskMarkRef *ref;
    u32 types, refs;
    u32 space, first, count;     /* those of the place he is in */
    OskPak *pak;
    const OskPakEntry *entry;
    u8 *shape[2];                /* the triangles of that place, and of the one before (a frame may still draw them) */
    const OskMarkVert *vert;     /* from vertex vert_at and index index_at on */
    const u16 *index;
    u32 vert_at, index_at;
    struct PMarksRead *read;     /* they are on their way: none is laid until they are here */
    struct { u32 at; u8 want, lies, tries; } live[PMARKS_LIVE]; /* at: index in ref + 1, 0 free */
    f32 look_in;
} s_pm;

static void pmarks_init(void) {
    OskPak *pak = NULL;
    const OskPakEntry *e = osk_assets_find(osk_path_key(OSK_MARKS_KEY_PATH), &pak);
    OskMarksHeader hd, *h = &hd;
    if (!e || e->size < sizeof hd || osk_pak_read_sync(pak, e, 0, &hd, sizeof hd) != (s64)sizeof hd) return;
    const int sound = h->magic == OSK_MARKS_MAGIC && h->version == OSK_MARKS_VERSION && !(h->type_offset & 7u) && !(h->ref_offset & 3u) && !(h->vert_offset & 1u) && !(h->index_offset & 1u) &&
                      h->type_offset >= sizeof hd && (u64)h->type_offset + (u64)h->type_count * sizeof(OskMarkType) <= h->ref_offset && (u64)h->ref_offset + (u64)h->ref_count * sizeof(OskMarkRef) <= h->vert_offset &&
                      (u64)h->vert_offset + (u64)h->vert_count * sizeof(OskMarkVert) <= h->index_offset && (u64)h->index_offset + (u64)h->index_count * 2u <= e->size;
    if (sound && !(s_pm.payload = malloc(h->vert_offset))) return;
    if (!sound || osk_pak_read_sync(pak, e, 0, s_pm.payload, h->vert_offset) != (s64)h->vert_offset) {
        free(s_pm.payload), s_pm.payload = NULL;
        OSK_LOGW("app: the table of placed marks is invalid");
        return;
    }
    osk_mem_track(OSK_MEM_WORLD, (ptrdiff_t)h->vert_offset);
    s_pm.pak = pak, s_pm.entry = e;
    s_pm.type = (const OskMarkType *)((const u8 *)s_pm.payload + h->type_offset), s_pm.types = h->type_count;
    s_pm.ref = (const OskMarkRef *)((const u8 *)s_pm.payload + h->ref_offset), s_pm.refs = h->ref_count;
    for (u32 i = 0; i < s_pm.refs; i++) {
        const OskMarkRef *r = &s_pm.ref[i];
        if (r->type >= s_pm.types || (u64)r->vert_first + r->vert_count > h->vert_count || (u64)r->index_first + r->index_count > h->index_count) { s_pm.refs = 0; return; }
    }
    OSK_LOGI("app: %u marks of %u kinds laid on the ground and walls", (unsigned)s_pm.refs, (unsigned)s_pm.types);
}
static u32 pmarks_from(u32 space) {
    u32 lo = 0, hi = s_pm.refs;
    while (lo < hi) {
        const u32 mid = (lo + hi) / 2u;
        if (s_pm.ref[mid].space < space) lo = mid + 1u;
        else hi = mid;
    }
    return lo;
}
/* The triangles of the marks of the place he is in: at most 1.7 MB (Tamriel), 0.15 s of the memory card. Read by the stream's
 * thread in pieces, so that nothing waits for them, neither the game nor what else is read. */
#define PMARKS_PIECE (64u << 10)
typedef struct PMarksRead {
    u8 *mem;
    u32 from[2], bytes[2]; /* vertices, indices: where in the payload */
    u32 at;                /* read so far */
    u32 vert_at, index_at;
} PMarksRead;
static void pmarks_read_next(PMarksRead *r);
static void pmarks_read_done(void *user, OskStreamId id, OskResult res, void *dst, u32 size) {
    PMarksRead *r = (PMarksRead *)user;
    (void)id, (void)dst;
    if (r != s_pm.read || res != OSK_OK) { /* he is somewhere else by now, or the card could not be read: laid by rays */
        if (r == s_pm.read) s_pm.read = NULL;
        free(r->mem), free(r);
        return;
    }
    r->at += size;
    pmarks_read_next(r);
}
static void pmarks_read_next(PMarksRead *r) {
    if (r->at < r->bytes[0] + r->bytes[1]) {
        const u32 k = r->at >= r->bytes[0], in = r->at - (k ? r->bytes[0] : 0u), left = r->bytes[k] - in, n = left < PMARKS_PIECE ? left : PMARKS_PIECE;
        if (osk_stream_request_entry(s_pm.pak, s_pm.entry, r->from[k] + in, r->mem + r->at, n, 1u, pmarks_read_done, r)) return;
        s_pm.read = NULL, free(r->mem), free(r);
        return;
    }
    free(s_pm.shape[0]);
    s_pm.shape[0] = r->mem, s_pm.vert = (const OskMarkVert *)r->mem, s_pm.index = (const u16 *)(r->mem + r->bytes[0]);
#if OSK_BIG_ENDIAN
    osk_le16_copy(r->mem + r->bytes[0], r->mem + r->bytes[0], r->bytes[1]); /* (the vertices are read through their struct) */
#endif
    s_pm.vert_at = r->vert_at, s_pm.index_at = r->index_at;
    s_pm.read = NULL, free(r);
}
static void pmarks_shapes(void) {
    const OskMarksHeader *h = (const OskMarksHeader *)s_pm.payload;
    free(s_pm.shape[1]);
    s_pm.shape[1] = s_pm.shape[0], s_pm.shape[0] = NULL, s_pm.vert = NULL, s_pm.index = NULL;
    s_pm.read = NULL; /* (one still on its way frees itself) */
    u32 v0 = ~0u, v1 = 0, i0 = ~0u, i1 = 0;
    for (u32 i = s_pm.first; i < s_pm.first + s_pm.count; i++) {
        const OskMarkRef *r = &s_pm.ref[i];
        if (!r->index_count) continue;
        if (r->vert_first < v0) v0 = r->vert_first;
        if (r->vert_first + r->vert_count > v1) v1 = r->vert_first + r->vert_count;
        if (r->index_first < i0) i0 = r->index_first;
        if (r->index_first + r->index_count > i1) i1 = r->index_first + r->index_count;
    }
    if (v1 <= v0 || i1 <= i0) return;
    PMarksRead *r = (PMarksRead *)calloc(1, sizeof *r);
    if (!r) return;
    r->bytes[0] = (v1 - v0) * (u32)sizeof(OskMarkVert), r->bytes[1] = (i1 - i0) * 2u;
    r->from[0] = h->vert_offset + v0 * (u32)sizeof(OskMarkVert), r->from[1] = h->index_offset + i0 * 2u;
    r->vert_at = v0, r->index_at = i0;
    if (!(r->mem = (u8 *)malloc(r->bytes[0] + r->bytes[1]))) { free(r); return; }
    s_pm.read = r;
    pmarks_read_next(r);
}
static f32 pmark_far(const OskMarkRef *r) {
    f32 d = 0.f;
    for (int k = 0; k < 3; k++) d += (r->pos[k] - A.player.pos[k]) * (r->pos[k] - A.player.pos[k]);
    return d;
}
static int pmark_on(const OskQuestSys *qs, const OskMarkRef *r) {
    if (r->parent ? osk_quest_ref_disabled_or(qs, r->parent, r->flags & OSK_MARKR_PARENT_OFF) != ((r->flags & OSK_MARKR_OPPOSITE) != 0) : r->flags & OSK_MARKR_OFF && osk_quest_ref_disabled_or(qs, r->ref, 1)) return 0;
    return !osk_quest_ref_disabled(qs, r->ref);
}
static void pmarks_forget(void) { /* the pool was cleared */
    memset(s_pm.live, 0, sizeof s_pm.live);
    s_pm.look_in = 0.f;
}
/* Which of them should lie. */
static void pmarks_look(const OskQuestSys *qs) {
    u32 at[PMARKS_LIVE], n = 0;
    f32 far_[PMARKS_LIVE];
    for (u32 i = 0; i < PMARKS_LIVE; i++) s_pm.live[i].want = 0;
    for (u32 i = s_pm.first; i < s_pm.first + s_pm.count; i++) {
        const f32 d = pmark_far(&s_pm.ref[i]);
        if (d > PMARKS_FAR * PMARKS_FAR || (n == PMARKS_LIVE && d >= far_[n - 1u])) continue;
        if (d > PMARKS_NEAR * PMARKS_NEAR) {
            u32 k = 0;
            while (k < PMARKS_LIVE && s_pm.live[k].at != i + 1u) k++;
            if (k == PMARKS_LIVE) continue;
        }
        if (!pmark_on(qs, &s_pm.ref[i])) continue;
        u32 k = n < PMARKS_LIVE ? n++ : n - 1u;
        for (; k && far_[k - 1u] > d; k--) far_[k] = far_[k - 1u], at[k] = at[k - 1u];
        far_[k] = d, at[k] = i + 1u;
    }
    for (u32 j = 0; j < n; j++)
        for (u32 i = 0; i < PMARKS_LIVE; i++) if (s_pm.live[i].at == at[j]) { s_pm.live[i].want = 1, at[j] = 0; break; }
    for (u32 i = 0; i < PMARKS_LIVE; i++) if (!s_pm.live[i].want && !s_pm.live[i].lies) s_pm.live[i].at = 0, s_pm.live[i].tries = 0;
    for (u32 j = 0, i = 0; j < n; j++) {
        if (!at[j]) continue;
        while (i < PMARKS_LIVE && s_pm.live[i].at) i++;
        if (i == PMARKS_LIVE) break;
        s_pm.live[i].at = at[j], s_pm.live[i].want = 1, s_pm.live[i].tries = 0;
    }
}
/* 1 when it lies, 0 not yet. */
static int pmark_lay(const OskMarkRef *r) {
    const OskMarkType *t = &s_pm.type[r->type];
    OskAppDecal d;
    memset(&d, 0, sizeof d);
    d.texture = mark_texture(t->texture), d.relief = t->relief ? mark_texture(t->relief) : 0, d.glow = t->glow ? mark_texture(t->glow) : 0;
    if (!d.texture || (t->relief && !d.relief) || (t->glow && !d.glow)) return 0;
    f32 w, tall, deep;
    d.quarter = (u8)osk_mark_size(t, r->ref, &w, &tall, &deep);
    const int cut = r->index_count && s_pm.vert;
    OskRayHit hit;
    if (cut) osk_le32_copy(hit.point, r->center, 12);
    else if (!A.col || !osk_collision_raycast(A.col, OSK_F3(r->pos), OSK_F3(r->ahead), 1000.f, &hit)) return 0; /* thrown from there (TESV.exe 0x4dd620, 0xd15470; the ref's scale counts for nothing) */
    d.id = r->ref, d.gloss = t->gloss, d.size[0] = 0.5f * w, d.size[1] = 0.5f * tall;
    memcpy(d.pos, hit.point, 12);
    for (int k = 0; k < 3; k++) d.normal[k] = -r->ahead[k], d.color[k] = (f32)t->color[k] / 255.f;
    d.color[3] = 1.f;
    f32 u[3], v[3];
    osk_gfx_decal_frame(d.normal, 0.f, u, v);
    d.angle = atan2f(-(r->up[0] * u[0] + r->up[1] * u[1] + r->up[2] * u[2]), r->up[0] * v[0] + r->up[1] * v[1] + r->up[2] * v[2]);
    osk_gfx_decal_frame(d.normal, d.angle, u, v);
    if (cut) d.vert = s_pm.vert + (r->vert_first - s_pm.vert_at), d.index = s_pm.index + (r->index_first - s_pm.index_at), d.verts = r->vert_count, d.indices = r->index_count;
    for (int c = 0; c < 9 && !cut; c++) {
        OskRayHit h;
        f32 o[3];
        for (int a = 0; a < 3; a++) o[a] = d.pos[a] + u[a] * d.size[0] * (f32)(c % 3 - 1) + v[a] * d.size[1] * (f32)(c / 3 - 1) + d.normal[a] * deep;
        if (osk_collision_raycast(A.col, o, OSK_F3(r->ahead), 2.f * deep, &h)) d.lift[c] = deep - h.distance;
        else d.bare |= (u16)(1u << c);
    }
    if (d.bare == 0x1FFu) return 0;
    f32 lift = 0.f; /* those without a surface hang on as the others lie */
    u32 n = 0;
    for (int c = 0; c < 9 && !cut; c++) if (!(d.bare >> c & 1u)) lift += d.lift[c], n++;
    for (int c = 0; c < 9; c++) if (d.bare >> c & 1u) d.lift[c] = n ? lift / (f32)n : 0.f;
    OskAppDecal *now = app_decal_new();
    if (now) *now = d;
    return now != NULL;
}
static void pmarks_frame(f32 dt) {
    const OskQuestSys *qs = osk_quest_app_sys();
    if (!s_pm.refs || !qs || DR.phase != OSK_APP_TRANSITION_NONE) return;
    const u32 space = DR.interior ? DR.interior_cell : DR.cur_world;
    if (space != s_pm.space) {
        s_pm.space = space, s_pm.first = pmarks_from(space), s_pm.count = pmarks_from(space + 1u) - s_pm.first;
        A.frame.decal_clear = 1, memset(s_marks_at, 0, sizeof s_marks_at), pmarks_forget(); /* (they point into the triangles) */
        pmarks_shapes();
    }
    int again = 0;
    if ((s_pm.look_in -= dt) <= 0.f) pmarks_look(qs), s_pm.look_in = 0.4f, again = 1;
    u32 laid = 0;
    for (u32 i = 0; i < PMARKS_LIVE; i++) {
        if (!s_pm.live[i].at) continue;
        const OskMarkRef *r = &s_pm.ref[s_pm.live[i].at - 1u];
        if (s_pm.live[i].lies && !s_pm.live[i].want) { /* far, or taken away */
            OskAppDecal *d = app_decal_new();
            if (!d) break;
            d->id = r->ref;
            s_pm.live[i].lies = 0, s_pm.live[i].at = 0;
        } else if (s_pm.live[i].lies) {
            if (again) { /* its pictures stay */
                const OskMarkType *t = &s_pm.type[r->type];
                mark_texture(t->texture), t->relief ? mark_texture(t->relief) : 0, t->glow ? mark_texture(t->glow) : 0;
            }
        } else if (laid < PMARKS_AT_ONCE && s_pm.live[i].want && s_pm.live[i].tries < PMARKS_TRIES) {
            if ((s_pm.live[i].tries && !again) || (s_pm.read && r->index_count)) continue;
            s_pm.live[i].lies = (u8)pmark_lay(r), s_pm.live[i].tries++, laid++;
        }
    }
}
