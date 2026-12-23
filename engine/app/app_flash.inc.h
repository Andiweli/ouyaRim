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
} FL;

/* A blow lands on the player, from `from` (0x6e4770: whoever strikes himself sees nothing). */
static void flash_blow(const f32 from[3]) {
    const f32 at[3] = {from[0], from[1], from[2] + 64.f};
    osk_imod_trigger(FLASH_GET_HIT, FLASH_HIT_STRENGTH, at, 0);
}
/* A fall, drowning, a harmful effect (0x6b7730). */
static void flash_pain(void) {
    if (CB.pc.dead || FL.pain_t > 0.f) return;
    FL.pain_t = FLASH_PAIN_DELAY_S;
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
    memset(&FL, 0, sizeof FL);
}
static void flash_frame(f32 dt) {
    if (FL.pain_t > 0.f) FL.pain_t -= dt;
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
