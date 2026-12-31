/* Included by app.c. What the screen does by itself, without a script asking (read in TESV.exe): a blow or pain blurs it
 * (GetHit), a spell leaving the player's hand and an explosion nearby play the modifier their records name, and with the
 * health nearly gone the heart is heard and the screen pulses with it. The modifiers are drawn by imod.c. */
#define FLASH_GET_HIT 0x00000162u     /* (the program's own form id: 0x51b8d0) */
#define FLASH_HIT_STRENGTH 1.5f       /* fGetHitPainMult */
#define FLASH_PAIN_DELAY_S 1.5f       /* fPainDelay */
#define FLASH_HEART_SLOW 0.2f         /* fPlayerHealthHeartbeatSlow: of the health */
#define FLASH_HEART_FAST 0.1f         /* fPlayerHealthHeartbeatFast */
#define FLASH_HEART_EVERY_S 2.f       /* 0x1277c88 */
#define FLASH_HEART_WEAK 0.8f         /* 0x1277c94 at FLASH_HEART_SLOW */
#define FLASH_HEART_STRONG 1.5f       /* 0x1277ca0 at FLASH_HEART_FAST */
#define FLASH_HEART_FADE_S 1.f       /* iPlayerHealthHeartbeatFadeMS */
static struct {
    f32 pain_t;     /* until pain shows again */
    f32 heart_t;    /* until the next pulse */
    int low, beat;  /* beat: which sound goes, 0 none, 1 slow, 2 fast */
    OskVoice heart;
    OskResTexture tex[2];
    struct { f32 x, y, half, u, v, a, t; } drop[OSK_SCREEN_DROPS]; /* blood on the screen; t: seconds it has been there */
    u32 drops;
    f32 cry_t;      /* until he cries out again */
    u32 cry_tries, cry_none;
} FL;

static u32 flash_next(void) { /* (its own: where the drops fall changes no fight) */
    static u32 x = 0x2545F491u;
    x ^= x << 13, x ^= x >> 17, x ^= x << 5;
    return x;
}
static f32 flash_rnd(void) { return (f32)(flash_next() & 0xFFFFu) * (1.f / 65535.f); }
/* Drops of blood on the screen (ScreenSplatter, 0x48a850, 0x4899d0): anywhere, no more than there is room for. */
static void flash_blood(s32 n) {
    static OskRecGmstCache c[7];
    const f32 lo = osk_rec_gmst_f32_cached(&c[0], "fBloodSplatterMinSize", 0.12f), hi = osk_rec_gmst_f32_cached(&c[1], "fBloodSplatterMaxSize", 0.18f);
    const f32 a0 = osk_rec_gmst_f32_cached(&c[2], "fBloodSplatterMinOpacity", 0.5f), a1 = osk_rec_gmst_f32_cached(&c[3], "fBloodSplatterMaxOpacity", 1.f);
    const f32 b0 = osk_rec_gmst_f32_cached(&c[4], "fBloodSplatterMinOpacity2", 0.3f), b1 = osk_rec_gmst_f32_cached(&c[5], "fBloodSplatterMaxOpacity2", 0.6f);
    const f32 thin = osk_rec_gmst_f32_cached(&c[6], "fBloodSplatterOpacityChance", 0.3f);
    for (; n > 0 && FL.drops < OSK_SCREEN_DROPS; n--) {
        const u32 i = FL.drops++;
        FL.drop[i].x = flash_rnd() * 2.f - 1.f, FL.drop[i].y = flash_rnd() * 2.f - 1.f, FL.drop[i].half = lo + (hi - lo) * flash_rnd();
        FL.drop[i].a = flash_rnd() < thin ? b0 + (b1 - b0) * flash_rnd() : a0 + (a1 - a0) * flash_rnd();
        FL.drop[i].u = flash_next() & 0x100u ? 0.5f : 0.f, FL.drop[i].v = flash_next() & 0x100u ? 0.5f : 0.f, FL.drop[i].t = 0.f;
    }
}
/* ... from a blow that took so much health (0x59a650; 0x6e51c5: a bash draws none). */
static void flash_bleeds(f32 damage) {
    static OskRecGmstCache c[4];
    const f32 margin = osk_rec_gmst_f32_cached(&c[0], "fBloodSplatterCountRandomMargin", 1.f);
    flash_blood((s32)(osk_rec_gmst_f32_cached(&c[1], "fBloodSplatterCountBase", 2.f) + osk_rec_gmst_f32_cached(&c[2], "fBloodSplatterCountDamageBase", 0.f) +
                      osk_rec_gmst_f32_cached(&c[3], "fBloodSplatterCountDamageMult", 0.1f) * damage + margin * (flash_rnd() * 2.f - 1.f)));
}
static void flash_blood_frame(f32 dt, const OskFrameView *v, OskScreenBlood *out) { /* 0x48aa50 */
    static OskRecGmstCache c[2];
    out->n = 0;
    for (int k = 0; k < 2; k++) { /* always at hand: a blow does not wait for a file */
        static const char *const name[2] = {"textures/blood/screenbloodalpha01opt.dds", "textures/blood/screenbloodcolor01opt.dds"};
        if (!FL.tex[k]) FL.tex[k] = osk_res_texture_acquire(osk_path_key(name[k]), 1e4f);
        else osk_res_touch(FL.tex[k], 1e4f);
    }
    if (!FL.drops) return;
    const f32 life = osk_rec_gmst_f32_cached(&c[0], "fBloodSplatterDuration", 20.f), fade = life * osk_rec_gmst_f32_cached(&c[1], "fBloodSplatterFadeStart", 0.4f);
    out->thick = osk_res_texture_gpu(FL.tex[0]), out->glow = osk_res_texture_gpu(FL.tex[1]);
    out->light[0] = out->light[1] = 0.f;
    const f32 *m = v->view_proj, *s = v->sun_dir, w = m[12] * s[0] + m[13] * s[1] + m[14] * s[2];
    if (!v->interior && w > 1e-3f)
        for (int k = 0; k < 2; k++) {
            const f32 at = (m[k * 4] * s[0] + m[k * 4 + 1] * s[1] + m[k * 4 + 2] * s[2]) / w;
            out->light[k] = at < -1.f ? -1.f : at > 1.f ? 1.f : at;
        }
    u32 n = 0;
    for (u32 i = 0; i < FL.drops; i++) {
        if ((FL.drop[i].t += dt) >= life) continue;
        FL.drop[n] = FL.drop[i];
        const f32 t = FL.drop[n].t;
        out->d[n].x = FL.drop[n].x, out->d[n].y = FL.drop[n].y, out->d[n].half = FL.drop[n].half, out->d[n].u = FL.drop[n].u, out->d[n].v = FL.drop[n].v;
        out->d[n].a = FL.drop[n].a * (t > fade ? (life - t) / (life - fade) : 1.f);
        n++;
    }
    out->n = FL.drops = n;
}

/* He is hurt and is heard, as anybody who is struck: the topic HitVoice has lines for every voice a player can have, each with
 * a chance of its own, so one look in eight finds none, and flash_frame asks again. */
static void flash_cry(void) {
    if (CB.pc.dead || beast_on() || A.player.underwater || FL.cry_t > 0.f || !osk_dialogue_bark(0x14u, OSK_FOURCC('H', 'I', 'T', '_'), 1)) return;
    OskDialogueStats st;
    osk_dialogue_stats(&st);
    FL.cry_t = 1.f + 2.f * flash_rnd(), FL.cry_tries = 3, FL.cry_none = st.barks_none;
}
/* A blow lands on the player, from `from` (0x6e4770: whoever strikes himself sees nothing). */
static void flash_blow(const f32 from[3]) {
    const f32 at[3] = {from[0], from[1], from[2] + 64.f};
    osk_imod_trigger(FLASH_GET_HIT, FLASH_HIT_STRENGTH, at, 0);
}
/* A fall, drowning, a harmful effect (0x6b7730). */
static void flash_pain(void) {
    if (CB.pc.dead || FL.pain_t > 0.f) return;
    FL.pain_t = FLASH_PAIN_DELAY_S;
    flash_cry();
    osk_imod_trigger(FLASH_GET_HIT, FLASH_HIT_STRENGTH, NULL, 0);
}
/* The player casts (0x659b00): the costliest effect's, unless it plays already. */
static void flash_cast(u32 imad) {
    if (imad) osk_imod_trigger(imad, 1.f, NULL, 1);
}
/* An explosion goes off (0x7928d0): by how near the player stands to it. */
static void flash_explosion(u32 imad, f32 radius, const f32 pos[3]) {
    if (!imad || CB.pc.dead) return;
    const f32 d[3] = {A.player.pos[0] - pos[0], A.player.pos[1] - pos[1], A.player.pos[2] - pos[2]};
    const f32 far2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
    const f32 k = radius > 0.f ? 1.f - far2 / (radius * radius) : 1.f;
    if (k > 0.f) osk_imod_trigger(imad, k, pos, 0);
}
static void flash_reset(void) {
    if (FL.heart) osk_audio_stop(FL.heart, 0.f);
    const OskResTexture tex[2] = {FL.tex[0], FL.tex[1]};
    memset(&FL, 0, sizeof FL);
    memcpy(FL.tex, tex, sizeof tex);
}
static void flash_frame(f32 dt) {
    if (FL.pain_t > 0.f) FL.pain_t -= dt;
    if (FL.cry_t > 0.f) FL.cry_t -= dt;
    if (FL.cry_tries) {
        OskDialogueStats st;
        osk_dialogue_stats(&st);
        if (CB.pc.dead || osk_dialogue_speaking(0x14u)) FL.cry_tries = 0;
        else if (st.barks_none != FL.cry_none) FL.cry_none = st.barks_none, FL.cry_tries--, osk_dialogue_bark(0x14u, OSK_FOURCC('H', 'I', 'T', '_'), 1);
    }
    if (!CB.ok || CB.pc.av.base[OSK_AV_HEALTH] <= 0.f) return;
    if (A.player.landed && CB.pc.last_fall_damage > 0.f) flash_pain();
    if (A.player.drown_damage > 0.f) flash_pain();
    const f32 share = CB.pc.av.cur[OSK_AV_HEALTH] / CB.pc.av.base[OSK_AV_HEALTH];
    const int low = share <= FLASH_HEART_SLOW, beat = share <= 0.f || !low ? 0 : share <= FLASH_HEART_FAST ? 2 : 1;
    if (beat != FL.beat) { /* 0x670fe0 */
        if (FL.heart) osk_audio_stop(FL.heart, beat ? 0.05f : FLASH_HEART_FADE_S);
        const OskSoundDesc *d = beat ? osk_audio_find_desc(osk_rec_dobj(beat == 2 ? OSK_DOBJ_HEARTBEAT_SOUND_FAST : OSK_DOBJ_HEARTBEAT_SOUND_SLOW)) : NULL;
        FL.heart = d ? osk_audio_play_desc(d, NULL, 1.f) : 0;
        FL.beat = beat;
        OSK_LOGI("app: heartbeat %s (%.0f%% health, voice %u)", beat == 2 ? "fast" : beat ? "slow" : "off", (double)(share * 100.f), (unsigned)FL.heart);
    }
    if (low && !FL.low) FL.heart_t = 0.f;
    FL.low = low;
    if (!low || (FL.heart_t -= dt) > 0.f) return; /* 0x746560, 0x7378f0 */
    const f32 s = share < FLASH_HEART_FAST ? FLASH_HEART_FAST : share;
    osk_imod_trigger(osk_rec_dobj(OSK_DOBJ_IMAGESPACE_LOW_HEALTH),
                     FLASH_HEART_WEAK + (FLASH_HEART_SLOW - s) / (FLASH_HEART_SLOW - FLASH_HEART_FAST) * (FLASH_HEART_STRONG - FLASH_HEART_WEAK), NULL, 0);
    FL.heart_t = FLASH_HEART_EVERY_S;
}
