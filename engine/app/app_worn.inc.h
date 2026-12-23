/* The effect shaders bodies and weapons wear (fx/body_fx.h), part of app.c: who wears which, and the textures of it.
 * Whoever knows of one says so again and again (worn_want); one nobody asks for any more fades out as its record says. */
#define WORN_MAX 32u
typedef struct Worn {
    u32 ref, efsh;           /* 0 = free */
    const OskRecEfsh *rec;
    OskBodyFx fx;
    f32 hold;                /* seconds it stays without being asked for, < 0 none */
    OskResTexture tex[3];    /* fill, palette, holes */
    u32 emit;                /* its particles (fx/body_emit.h), 0 none */
    u8 on, seen;             /* OSK_LAYER_*; there is something to be seen now */
    OskMembrane look;
} Worn;
static struct { Worn e[WORN_MAX]; u32 live; f32 look_in; u32 drawn; } s_worn;

#define WORN_VEILED OSK_LAYER_KINDS /* a see-through body: its colour is in it already (osk_actors_set_glow), here only the particles */
/* Where a particle of somebody's shader comes from: a weapon's along its blade, a body's from the hide. The player's body: seen
 * through his eyes from the hands, else all of him. */
static int worn_point(u32 ref, u32 on, u32 *rng, f32 pos[3], f32 out[3]) {
    if (on == OSK_LAYER_WEAPON || on == OSK_LAYER_OFFHAND) {
        static u32 node[2];
        if (!node[0]) node[0] = osk_anim_name_hash("WEAPON"), node[1] = osk_anim_name_hash("SHIELD");
        const u32 b = node[on == OSK_LAYER_OFFHAND];
        f32 m[12], q[2];
        if (!(ref == 0x14u ? osk_body_node_xform(b, m) : osk_actors_node_xform(ref, b, m))) return 0;
        for (int i = 0; i < 2; i++) *rng = *rng * 1664525u + 1013904223u, q[i] = (f32)(*rng >> 8) / 16777216.f;
        const f32 a = q[0] * 6.2831853f, c = cosf(a), s = sinf(a), at = 8.f + 60.f * q[1];
        for (int k = 0; k < 3; k++) pos[k] = m[k * 4 + 3] + m[k * 4 + 1] * at, out[k] = m[k * 4] * c + m[k * 4 + 2] * s;
        return 1;
    }
    if (ref != 0x14u) return osk_actors_emit_point(ref, rng, pos, out);
    f32 r[4];
    for (int i = 0; i < 4; i++) *rng = *rng * 1664525u + 1013904223u, r[i] = (f32)(*rng >> 8) / 16777216.f;
    const f32 a = r[0] * 6.2831853f;
    out[0] = cosf(a), out[1] = sinf(a), out[2] = 0.f;
    if (A.camera.mode == OSK_CAMERA_FIRST && osk_body_hand_pos(r[1] < 0.5f, pos)) {
        for (int k = 0; k < 3; k++) pos[k] += (r[2] * 2.f - 1.f) * 8.f * (k == 2 ? 1.f : out[k]);
        return 1;
    }
    memcpy(pos, A.player.pos, 12);
    pos[2] += 10.f + 110.f * r[1];
    return 1;
}
static void worn_free(Worn *w) {
    if (w->emit) osk_body_emit_stop(w->emit);
    for (int k = 0; k < 3; k++) if (w->tex[k]) osk_res_release(w->tex[k]);
    memset(w, 0, sizeof *w);
    s_worn.live--;
}
static void worn_reset(void) {
    osk_body_emit_reset();
    for (u32 i = 0; i < WORN_MAX; i++) if (s_worn.e[i].efsh) worn_free(&s_worn.e[i]);
    s_worn.look_in = 0.f;
}
static void worn_want(u32 ref, u32 efsh, u32 on, f32 hold, f32 ago) { /* ago: how long it has had it already */
    Worn *slot = NULL;
    for (u32 i = 0; i < WORN_MAX; i++) {
        Worn *w = &s_worn.e[i];
        if (!w->efsh) { if (!slot) slot = w; continue; }
        if (w->ref != ref || w->efsh != efsh || w->on != on) continue;
        if (w->fx.ending) { /* (again) */
            osk_body_fx_start(&w->fx, w->rec);
            if (!w->emit) w->emit = osk_body_emit_start(ref, on, w->rec, 0.f);
        }
        if (hold > w->hold) w->hold = hold;
        return;
    }
    const OskRecEfsh *r = slot && efsh ? osk_rec_efsh(efsh) : NULL;
    const int bare = r && (r->d.flags & OSK_EFSH_F_NO_MEMBRANE), gives = osk_body_emit_has(r);
    if (!r || (!gives && (on == WORN_VEILED || (bare && !r->texture_key[OSK_EFSH_TEX_HOLES])))) return;
    slot->ref = ref, slot->efsh = efsh, slot->on = (u8)on, slot->rec = r, slot->hold = hold;
    osk_body_fx_start(&slot->fx, r);
    for (f32 t = ago < 60.f ? ago : 60.f; t > 0.6f; t -= 0.05f) osk_body_fx_step(&slot->fx, 0.05f); /* (else it has just come) */
    const u64 key[3] = {bare ? 0 : r->texture_key[OSK_EFSH_TEX_FILL],
                        !bare && r->d.flags & (OSK_EFSH_F_MEMBRANE_GRAY_COLOR | OSK_EFSH_F_MEMBRANE_GRAY_ALPHA) ? r->texture_key[OSK_EFSH_TEX_MEMBRANE_PALETTE] : 0,
                        r->texture_key[OSK_EFSH_TEX_HOLES]};
    for (int k = 0; k < 3; k++) slot->tex[k] = key[k] ? osk_res_texture_acquire(key[k], 1e4f) : 0;
    if (gives) osk_body_emit_set_point_fn(worn_point), slot->emit = osk_body_emit_start(ref, on, r, ago > 0.6f ? ago : 0.f);
    s_worn.live++;
    OSK_LOGI("app: %08x wears shader %08x (%s)", (unsigned)ref, (unsigned)efsh, on == OSK_LAYER_BODY ? "body" : on == WORN_VEILED ? "see-through" : "weapon");
}
/* The layers over somebody (`kind` of him) this frame: in frame memory, the renderer reads them later. */
static u32 worn_looks(u32 ref, int kind, f32 feet, f32 height, const OskMembrane **out, u32 cap) {
    u32 n = 0;
    for (u32 i = 0; i < WORN_MAX && n < cap; i++) {
        const Worn *w = &s_worn.e[i];
        if (!w->efsh || w->ref != ref || !w->seen || w->on == WORN_VEILED) continue;
        if (w->on != kind && (w->on != OSK_LAYER_BODY || (w->look.flags & (OSK_EFSH_F_NO_WEAPONS | OSK_EFSH_F_SKIN_ONLY)))) continue;
        OskMembrane *l = (OskMembrane *)osk_frame_alloc(sizeof *l, 16);
        if (!l) break;
        *l = w->look;
        l->up[0] = 1.f / (height > 1.f ? height : 128.f), l->up[1] = feet;
        out[n++] = l;
    }
    s_worn.drawn += n;
    return n;
}
/* Each frame, before anybody is drawn. */
static void worn_step(f32 dt) {
    const OskMagic *m = app_magic_state();
    for (u32 i = 0; m && m->shader_n && i < OSK_MAGIC_MAX_SHADERS; i++)
        if (m->shader[i].remaining > 0.f) worn_want(m->shader[i].target ? m->shader[i].target : 0x14u, m->shader[i].efsh, OSK_LAYER_BODY, 0.f, 0.f);
    for (int k = 0; k < 2; k++) if (CB.weapon_shader[k]) worn_want(0x14u, CB.weapon_shader[k], k ? OSK_LAYER_OFFHAND : OSK_LAYER_WEAPON, 0.f, 0.f);
    OskQuestSys *qs = osk_quest_app_sys();
    if (qs && (s_worn.look_in -= dt) <= 0.f) { /* what scripts have put on (a look at their store) */
        u32 ref[16], e[16];
        f32 ago[16];
        const u32 n = osk_quest_shaders(qs, ref, e, ago, 16);
        OskActorState as;
        for (u32 i = 0; i < n; i++) if (ref[i] == 0x14u || osk_actors_get_loaded(ref[i], &as)) worn_want(ref[i], e[i], OSK_LAYER_BODY, 0.6f, ago[i]);
        s_worn.look_in = 0.4f;
    }
    for (u32 i = 0; s_worn.live && i < WORN_MAX; i++) {
        Worn *w = &s_worn.e[i];
        if (!w->efsh) continue;
        if (w->hold < 0.f && !w->fx.ending) { /* nobody has asked since the last frame */
            w->fx.ending = 1;
            if (w->emit) osk_body_emit_stop(w->emit), w->emit = 0;
            if (w->rec->d.flags & OSK_EFSH_F_NO_MEMBRANE) { worn_free(w); continue; }
        }
        w->hold -= dt > 1e-4f ? dt : 1e-4f;
        if (!osk_body_fx_step(&w->fx, dt)) { worn_free(w); continue; }
        w->seen = (u8)osk_body_fx_look(&w->fx, w->rec, &w->look);
        for (int k = 0; k < 3; k++) {
            if (!w->tex[k]) continue;
            osk_res_touch(w->tex[k], 1e4f);
            const OskGpuTexture t = osk_res_texture_gpu(w->tex[k]);
            if (!t) w->seen = 0; /* not there yet */
            *(k == 2 ? &w->look.holes : k ? &w->look.palette : &w->look.texture) = t;
        }
    }
    osk_actors_set_layers(s_worn.live ? worn_looks : NULL);
}
