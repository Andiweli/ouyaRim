/* App glue for engine/magic (Agent M1). See app_magic.h. */
#include "app/app_magic.h"
#include "app/app_physics.h"
#include "app/app.h"

#include <osk/records.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "actor/actor.h"
#include "audio/audio.h"
#include "core/log.h"
#include "asset/stream.h"
#include "core/profile.h"
#include "game/collision.h"
#include "game/player_body.h"
#include "game/rec_lookup.h"
#include "app/app_skills.h"
#include "magic/magic_data.h"
#include "ui/ui.h"
#include <osk/records_magic.h>
#include "magic/magic_fx.h"
#include "dialogue/dialogue.h"
#include "app/fx_art.h"
#include "platform/file.h"

/* Native Skyrim LE starting spells: NPC_ Player (0x00000007) SPLO = Flames + Healing (+ PCHealRateCombat ability);
 * MQ101QuestScript.AddRaceSpells grants Breton -> Conjure Familiar, Dark Elf -> Sparks, High Elf -> Fury.
 * Firebolt and Candlelight are NOT starting spells (used only on demand by automagic capture scenarios). */
#define NPC_PLAYER 0x00000007u
#define RACE_BRETON 0x00013741u
#define RACE_DARK_ELF 0x00013742u
#define RACE_HIGH_ELF 0x00013743u
#define RACE_NORD 0x00013746u
#define SPL_FLAMES 0x00012FCDu
#define SPL_SPARKS 0x0002DD2Au
#define SPL_FIREBOLT 0x00012FD0u
#define SPL_HEALING 0x00012FCCu
#define SPL_CANDLELIGHT 0x00043324u
#define SPL_FURY 0x0004DEEBu
#define SPL_CONJURE_FAMILIAR 0x000640B6u
#define SHO_UNRELENTING_FORCE 0x00013E07u
/* T-QUEST6: the main quest's shouts (Skyrim.esm SHOU) */
#define SHO_WHIRLWIND_SPRINT 0x0002F7BAu
#define SHO_DRAGONREND 0x00044250u
#define SHO_CLEAR_SKIES 0x0003CD34u
/* T-QUEST7: Fire Breath (MQ204: Paarthurnax asks for it) and Call Dragon (MQ301: Odahviing) */
#define SHO_FIRE_BREATH 0x0003F9EAu
#define SHO_CALL_DRAGON 0x00046B8Cu
static const u32 kShouts[] = {SHO_UNRELENTING_FORCE, SHO_WHIRLWIND_SPRINT, SHO_DRAGONREND, SHO_CLEAR_SKIES, SHO_FIRE_BREATH, SHO_CALL_DRAGON};
#define MAX_SHOUTS 6
static const u32 kPlayerFallback[] = {SPL_FLAMES, SPL_HEALING};
#define MAX_SPELLS 16
#define SHOUT_TAP_S 0.25f   /* SQUARE shorter than this = draw / sheathe */
#define RES_CACHE 48

enum { SC_FLAMES = 0, SC_SPARKS, SC_FIREBOLT, SC_HEALING, SC_FORCE, SC_CANDLE, SC_COUNT };
static const char *const kScenario[SC_COUNT] = {"flames", "sparks", "firebolt", "healing", "force", "candle"};

static struct {
    int ok, audio_ok;
    OskMagic m;
    OskMagicData data;
    OskMagicSpell spells[MAX_SPELLS];
    u32 spell_n;
    OskMagicShout shouts[MAX_SHOUTS]; /* T-QUEST6: every shout the app can use (kShouts order) */
    u8 shout_ok[MAX_SHOUTS];
    u32 shout_woops[MAX_SHOUTS][3];
    int cur_shout;           /* index into shouts of the voice slot, -1 none */
    int have_shout;          /* any shout loaded */
    u32 powers[4], power_n;  /* SPEL forms: the race's */
    u32 abilities[8], ability_n;
    u32 player_race, race_spell; /* active RACE form and racial bonus starting spell (if any) */
    OskMagicShout power;     /* the one in the voice slot: a shout of one word, ready again after a day */
    f32 other_cooldown;      /* of shouts while a power is in the slot, and the other way round */
    u32 shouts_seen;         /* OskMagic.shouts already reported to on_shout */
    u32 (*on_shout)(u32 shout, u32 level, u32 spell, const f32 dir[3], u32 *reached, u32 cap);
    int equipped[OSK_MAGIC_HANDS]; /* index into spells, -1 = weapon / shield */
    OskActorValues *pav;
    f32 skill_acc[5];        /* T-SKILLS: base XP of the five schools not yet reported (concentration casts) */
    f32 skill_acc_t;
    f32 player_res[OSK_MAGIC_RES_COUNT];
    AppMagicHitFn on_hit;
    void (*on_cast)(u32 spell);
    void (*on_effect)(u32 ref, u32 spell, u32 mgef);
    void (*on_equip_shout)(u32 shout);
    int (*shout_words)(const u32 words[3]);
    u32 shout_words_n;       /* T-QUEST5: how many words of the voice-slot shout the player can use */
    const OskCollisionWorld *col;
    /* input */
    u8 held[OSK_MAGIC_HANDS], shout_held, sq_down;
    u8 shout_long_said;      /* issue #4: the held shout's "Fus..." was said */
    f32 sq_t;
    /* T-HUD2 HUD events, latched until app_magic_hud_state() reads them */
    u8 ev_magicka, ev_shout;
    u32 fizzles_seen;
    /* menu */
    int menu, menu_sel;
    /* NPC resistances (race + NPC ability spells), by actor ref */
    /* T-P4: NPC_ spell lists are outside the resident NPC_ rows: streamed on first sight (was 1 sync read) */
    struct { u32 ref; f32 res[OSK_MAGIC_RES_COUNT]; OskStreamId sid; u32 forms[24]; u32 race_k; u8 pending; } rc[RES_CACHE];
    u32 rc_n;
    u32 cap_npc[OSK_MAGIC_MAX_TARGETS], cap_ref[OSK_MAGIC_MAX_TARGETS], cap_n;
    OskRecLookup npc, race;
    /* automagic */
    int autoplay, auto_all;
    u32 auto_sc;
    f32 auto_step, auto_t, auto_phase_t;
    int auto_equipped_sc, auto_candle_done;
    f32 target_dist;
    f32 freeze_t;            /* capture aid: magic + fx frozen (world keeps running) so 1 s window shots catch events */
    u32 freezes;
    u8 freeze_pending;
    f32 freeze_delay;        /* streams: let the particles reach the target first */
    /* stats / logs */
    u32 frame, sounds_played, sounds_missing, hits_logged;
    u32 missing_sndr[16], missing_n;
    u32 frame_us, frame_us_max;
    u32 lights, peak_lights;  /* magic point lights merged this frame / max (of 4 total) */
    u32 busy_frames;         /* frames with a cast, projectile, wave or visual effect alive */
    u64 busy_us;
    u32 peak_draws, peak_tris;
    f32 peak_px;
    char status[384];
} M;

/* ------------------------------------------------------------------ hooks */
static int rc_find(u32 ref) {
    for (u32 i = 0; i < M.rc_n; i++)
        if (M.rc[i].ref == ref) return (int)i;
    return -1;
}

static const f32 *npc_resist(u32 ref) {
    int i = rc_find(ref);
    return i >= 0 && !M.rc[i].pending ? M.rc[i].res : NULL;
}

/* T-P4: the NPC's own spell list arrived (race spells were copied from the resident RACE table at request time) */
static void npc_list_done(void *user, OskStreamId id, OskResult r, void *dst, u32 size) {
    (void)dst;
    u32 slot = (u32)(uintptr_t)user;
    if (slot >= RES_CACHE || M.rc[slot].sid != id || !M.rc[slot].pending) return; /* slot reused: buffer is in M */
    M.rc[slot].sid = 0;
    M.rc[slot].pending = 0;
    if (r != OSK_OK) return;
    u32 kn = size / 4u, k = M.rc[slot].race_k;
    memmove(M.rc[slot].forms + kn, M.rc[slot].forms + 12, k * 4u); /* [npc list | race list] */
    if (kn + k) osk_magic_resist_from_spells(&M.data, M.rc[slot].forms, kn + k, M.rc[slot].res);
}

static void npc_resist_cache(u32 ref, u32 npc_id) { /* first sight, at most once per ref */
    if (rc_find(ref) >= 0 || !M.data.ok) return;
    u32 slot = M.rc_n < RES_CACHE ? M.rc_n++ : (ref % RES_CACHE);
    if (M.rc[slot].pending && M.rc[slot].sid && osk_stream_cancel(M.rc[slot].sid) == 0) return; /* read running into it */
    M.rc[slot].ref = ref;
    M.rc[slot].pending = 0;
    M.rc[slot].sid = 0;
    memset(M.rc[slot].res, 0, sizeof M.rc[slot].res);
    OskRecNpc n;
    OskRecRace r;
    u32 *forms = M.rc[slot].forms, k = 0, kr = 0, off = 0, bytes = 0;
    if (!osk_rec_lookup_row(&M.npc, npc_id, &n, sizeof n)) return;
    if (osk_rec_lookup_row(&M.race, n.race, &r, sizeof r)) kr = osk_rec_lookup_list(&M.race, r.spells, 1, forms + 12, 12);
    int res = osk_rec_lookup_list_range(&M.npc, n.spells, 1, 12, &off, &bytes);
    if (res == 0) { /* not resident: stream the list, resist stays 0 until it lands (a few frames) */
        M.rc[slot].race_k = kr;
        M.rc[slot].pending = 1;
        M.rc[slot].sid = osk_stream_request_entry((const OskPak *)M.npc.pak, (const OskPakEntry *)M.npc.entry, off, forms,
                                                  bytes, 0x7ffffc00u, npc_list_done, (void *)(uintptr_t)slot);
        if (M.rc[slot].sid) return;
        M.rc[slot].pending = 0; /* pool full: resist from the race spells only */
    } else if (res == 1) {
        k = osk_rec_lookup_list(&M.npc, n.spells, 1, forms, 12);
    }
    memmove(forms + k, forms + 12, kr * 4u);
    k += kr;
    if (k) osk_magic_resist_from_spells(&M.data, forms, k, M.rc[slot].res);
}

static int h_target(void *user, u32 id, OskMagicTargetInfo *out) {
    (void)user;
    if (id == 0) {
        if (!M.pav) return 0;
        out->av = M.pav;
        memcpy(out->resist, M.player_res, sizeof out->resist);
        out->dead = M.pav->cur[OSK_AV_HEALTH] <= 0.f;
        return 1;
    }
    OskCombatant *c = osk_combatant_get(id);
    if (!c) return 0;
    out->av = &c->av;
    const f32 *r = npc_resist(id);
    if (r) memcpy(out->resist, r, sizeof out->resist);
    out->dead = (c->flags & OSK_CBT_F_DEAD) != 0;
    out->essential = (c->flags & OSK_CBT_F_ESSENTIAL) != 0;
    return 1;
}

static void h_hit(void *user, u32 id, const OskMagicHitEvent *e) {
    (void)user;
    if (id == 0) return; /* self (healing): nothing for the app */
    u32 npc = 0;
    for (u32 i = 0; i < M.cap_n; i++)
        if (M.cap_ref[i] == id) npc = M.cap_npc[i];
    if (e->push[0] != 0.f || e->push[1] != 0.f) {
        f32 v[2] = {e->push[0], e->push[1]};
        osk_actors_knockback(id, v, M.m.gmst.knockback_time);
    }
    if (M.on_hit) M.on_hit(id, npc, e);
    if (M.autoplay && e->first && !M.freeze_pending) { /* first contact of a stream / bolt / wave: capture freeze */
        M.freeze_pending = 1;
        M.freeze_delay = 0.f;
        for (int h = 0; h < OSK_MAGIC_HANDS; h++)
            if (M.m.hand[h].spell && M.m.hand[h].spell->form_id == e->spell && M.m.hand[h].spell->cast_type == OSK_CAST_CONCENTRATION)
                M.freeze_delay = 0.6f;
    }
    if (e->first || e->killed || e->archetype == OSK_MGEF_ARCH_STAGGER || (M.hits_logged++ % 60) == 0) {
        OskCombatant *c = osk_combatant_get(id);
        OSK_LOGI("magic: %08x hit by %08x (mgef %08x arch %u)%s: %.1f damage%s%s -> health %.0f%s", (unsigned)id,
                 (unsigned)e->spell, (unsigned)e->mgef, e->archetype, e->first ? " first" : "", (double)e->damage,
                 e->archetype == OSK_MGEF_ARCH_STAGGER ? " STAGGER" : "",
                 (e->push[0] != 0.f || e->push[1] != 0.f) ? " +knockback" : "", c ? (double)c->av.cur[0] : -1.0,
                 e->killed ? " KILLED" : "");
    }
}

static int h_raycast(void *user, const f32 from[3], const f32 dir[3], f32 len, f32 *t) {
    (void)user;
    if (!M.col) return 0;
    OskRayHit hit;
    if (!osk_collision_raycast(M.col, from, dir, len, &hit)) return 0;
    *t = hit.distance;
    return 1;
}

static u32 h_sound(void *user, u32 sndr, const f32 pos[3], int loop) {
    (void)user;
    if (!sndr || !M.audio_ok) return 0;
    const OskSoundDesc *d = osk_audio_find_desc(sndr);
    if (!d) {
        M.sounds_missing++;
        for (u32 i = 0; i < M.missing_n; i++)
            if (M.missing_sndr[i] == sndr) return 0;
        if (M.missing_n < 16) M.missing_sndr[M.missing_n++] = sndr;
        OSK_LOGW("magic: sound SNDR %08x not in the converted sound descriptors (silent)", (unsigned)sndr);
        return 0;
    }
    OskVoice v = osk_audio_play_desc(d, pos, 1.f);
    M.sounds_played++;
    if (M.sounds_played <= 24 || (M.sounds_played % 50) == 0)
        OSK_LOGI("magic: sound SNDR %08x%s -> voice %u (play #%u)", (unsigned)sndr, loop ? " (loop)" : "", (unsigned)v,
                 M.sounds_played);
    return v;
}

/* T-SKILLS: casts train their school; concentration ticks are summed and reported about once a second */
/* T-QUEST5: quest events (OnSpellCast / OnMagicEffectApply) */
static void h_cast(void *user, u32 spell) {
    (void)user;
    if (M.on_cast) M.on_cast(spell);
}
static void h_effect(void *user, u32 id, u32 spell, u32 mgef) {
    (void)user;
    if (M.on_effect) M.on_effect(id ? id : 0x14u, spell, mgef);
}
static int shout_words_of(int i) { return M.shout_words ? M.shout_words(M.shout_woops[i]) : -1; }
static u32 shout_words_now(void) {
    int n = M.cur_shout >= 0 ? shout_words_of(M.cur_shout) : -1;
    return n < 0 ? 3u : (u32)n;
}
/* T-QUEST6: a shout is in the menu once the player has a word of it (quest state); without quest data only Unrelenting
 * Force, as before. The slice's starting shout (index 0) is always listed. */
static int shout_listed(int i) {
    if (!M.shout_ok[i]) return 0;
    if (i == 0) return 1;
    int n = shout_words_of(i);
    return n > 0;
}
static int shout_menu_index(u32 k) { /* k-th listed shout -> index, -1 none */
    for (int i = 0; i < MAX_SHOUTS; i++)
        if (shout_listed(i) && k-- == 0) return i;
    return -1;
}
static u32 shout_menu_n(void) {
    u32 n = 0;
    for (int i = 0; i < MAX_SHOUTS; i++) n += (u32)shout_listed(i);
    return n;
}
static int power_on(void) { return M.m.shout == &M.power; }
/* the shout into the voice slot with the words the player has unlocked */
static void shout_equip_i(int i, int event) {
    if (i < 0 || i >= MAX_SHOUTS || !M.shout_ok[i]) return;
    if (power_on()) {
        f32 c = M.m.shout_cooldown;
        M.m.shout_cooldown = M.other_cooldown;
        M.other_cooldown = c;
    }
    M.cur_shout = i;
    M.shout_words_n = shout_words_now();
    osk_magic_set_shout(&M.m, &M.shouts[i], M.shout_words_n);
    if (event && M.on_equip_shout) M.on_equip_shout(M.shouts[i].form_id);
    if (event) OSK_LOGI("magic: voice slot = %s (%u words)", M.shouts[i].name, M.shout_words_n);
}
static void power_equip(u32 form) {
    memset(&M.power, 0, sizeof M.power);
    if (!osk_magic_load_spell(&M.data, form, &M.power.spells[0])) return;
    if (!power_on()) {
        f32 c = M.m.shout_cooldown;
        M.m.shout_cooldown = M.other_cooldown;
        M.other_cooldown = c;
    }
    M.power.form_id = form;
    memcpy(M.power.name, M.power.spells[0].name, sizeof M.power.name);
    M.power.word_count = 1;
    M.power.recovery[0] = M.power.recovery[1] = M.power.recovery[2] = 86400.f / 20.f; /* once a day at the usual time scale */
    M.cur_shout = -1;
    M.shout_words_n = 1;
    osk_magic_set_shout(&M.m, &M.power, 1);
}
static void shout_equip(int event) { shout_equip_i(M.cur_shout >= 0 ? M.cur_shout : 0, event); }
static void h_skill(void *user, s16 skill_av, f32 base_xp) {
    (void)user;
    int k = skill_av - OSK_AVI_ALTERATION;
    if (k >= 0 && k < 5) M.skill_acc[k] += base_xp;
}
static f32 school_skill(int skill_av) {
    return skill_av >= OSK_AVI_ALTERATION && skill_av <= OSK_AVI_RESTORATION ? app_skill_value(skill_av) : 0.f;
}

static void h_sound_stop(void *user, u32 voice) {
    (void)user;
    if (voice) osk_audio_stop((OskVoice)voice, 0.15f);
}

/* ------------------------------------------------------------------ spells */
static int spell_index(u32 form) {
    for (u32 i = 0; i < M.spell_n; i++)
        if (M.spells[i].form_id == form) return (int)i;
    if (!M.data.ok || M.spell_n >= MAX_SPELLS || !form) return -1;
    if (!osk_magic_load_spell(&M.data, form, &M.spells[M.spell_n])) return -1;
    return (int)M.spell_n++;
}

int app_magic_learn(u32 spell) { /* 1 = it is new */
    if (!M.ok) return 0;
    const u32 n0 = M.spell_n;
    const int i = spell_index(spell);
    if (i < 0) { OSK_LOGW("magic: learnt spell %08x not loaded (%u known)", (unsigned)spell, (unsigned)n0); return 0; }
    if (M.spell_n == n0) return 0;
    if (M.spells[i].type != OSK_SPEL_SPELL) { M.spell_n = n0; return 0; } /* powers, abilities: not in a hand */
    OSK_LOGI("magic: learnt %08x %s", (unsigned)spell, M.spells[i].name);
    return 1;
}

static void body_hands(void);
static void equip(int hand, int idx);
static void loadout_default(void);

int app_magic_unlearn(u32 spell) {
    if ((!M.ok && !M.data.ok) || !spell) return 0;
    int idx = -1;
    for (u32 i = 0; i < M.spell_n; i++)
        if (M.spells[i].form_id == spell) { idx = (int)i; break; }
    if (idx < 0) return 0;
    for (int h = 0; h < OSK_MAGIC_HANDS; h++)
        if (M.equipped[h] == idx) equip(h, -1);
    for (u32 i = (u32)idx; i + 1 < M.spell_n; i++) M.spells[i] = M.spells[i + 1];
    M.spell_n--;
    for (int h = 0; h < OSK_MAGIC_HANDS; h++) {
        if (M.equipped[h] > idx) M.equipped[h]--;
        if (M.equipped[h] >= 0) M.m.hand[h].spell = &M.spells[M.equipped[h]];
    }
    if (M.race_spell == spell) M.race_spell = 0;
    OSK_LOGI("magic: unlearnt %08x (%u known)", (unsigned)spell, (unsigned)M.spell_n);
    return 1;
}

static u32 race_bonus_spell(u32 race) {
    switch (race) {
    case RACE_BRETON: return SPL_CONJURE_FAMILIAR;
    case RACE_DARK_ELF: return SPL_SPARKS;
    case RACE_HIGH_ELF: return SPL_FURY;
    default: return 0u;
    }
}

/* Native Skyrim LE: Player NPC_ (0x00000007) SPLO spells (Flames, Healing), fallback when NPC_ row is absent. */
static void load_player_base_spells(void) {
    u32 loaded = 0;
    OskRecNpc pn;
    if (M.npc.ok && osk_rec_lookup_row(&M.npc, NPC_PLAYER, &pn, sizeof pn)) {
        u32 forms[12];
        u32 k = osk_rec_lookup_list(&M.npc, pn.spells, 1, forms, 12);
        for (u32 i = 0; i < k; i++) {
            OskRecSpel sp;
            if (!osk_rec_lookup_row(&M.data.spel, forms[i], &sp, sizeof sp) || sp.type != OSK_SPEL_SPELL) continue;
            if (spell_index(forms[i]) >= 0) loaded++;
        }
    }
    if (!loaded) {
        for (u32 i = 0; i < sizeof kPlayerFallback / sizeof kPlayerFallback[0]; i++)
            if (spell_index(kPlayerFallback[i]) < 0) OSK_LOGW("magic: starter spell %08x not loaded", (unsigned)kPlayerFallback[i]);
    }
}

void app_magic_set_race(u32 race) {
    if (!M.ok && !M.data.ok) return;
    if (!race) race = RACE_NORD;
    const u32 old_bonus = M.race_spell;
    const u32 new_bonus = race_bonus_spell(race);
    M.player_race = race;
    memset(M.player_res, 0, sizeof M.player_res);
    M.power_n = M.ability_n = 0;
    OskRecRace r;
    if (M.race.ok && osk_rec_lookup_row(&M.race, race, &r, sizeof r)) {
        u32 forms[12];
        u32 k = osk_rec_lookup_list(&M.race, r.spells, 1, forms, 12);
        osk_magic_resist_from_spells(&M.data, forms, k, M.player_res);
        for (u32 i = 0; i < k; i++) {
            OskRecSpel sp;
            if (!osk_rec_lookup_row(&M.data.spel, forms[i], &sp, sizeof sp)) continue;
            if ((sp.type == OSK_SPEL_POWER || sp.type == OSK_SPEL_LESSER_POWER) && M.power_n < 4) M.powers[M.power_n++] = forms[i];
            else if (sp.type == OSK_SPEL_ABILITY && M.ability_n < 8) M.abilities[M.ability_n++] = forms[i];
            else if (sp.type == OSK_SPEL_SPELL) spell_index(forms[i]);
        }
    }
    if (power_on()) {
        int keep = 0;
        for (u32 i = 0; i < M.power_n; i++) keep |= M.powers[i] == M.power.form_id;
        if (!keep) {
            if (M.have_shout) shout_equip(0);
            else osk_magic_set_shout(&M.m, NULL, 0);
        }
    }
    if (old_bonus && old_bonus != new_bonus) app_magic_unlearn(old_bonus);
    M.race_spell = 0;
    if (new_bonus) {
        int already = 0;
        for (u32 i = 0; i < M.spell_n; i++) already |= M.spells[i].form_id == new_bonus;
        if (spell_index(new_bonus) >= 0 && !already) M.race_spell = new_bonus;
    }
    OSK_LOGI("magic: race %08x -> %u spells, %u powers, %u abilities, resist F/S/Fr/M %.0f/%.0f/%.0f/%.0f%%",
             (unsigned)race, (unsigned)M.spell_n, (unsigned)M.power_n, (unsigned)M.ability_n,
             (double)M.player_res[0], (double)M.player_res[1], (double)M.player_res[2], (double)M.player_res[3]);
}

void app_magic_new_game(u32 race) {
    if (!M.ok) return;
    osk_magic_cancel(&M.m);
    M.menu = 0;
    equip(0, -1);
    equip(1, -1);
    M.spell_n = 0;
    M.race_spell = 0;
    load_player_base_spells();
    app_magic_set_race(race ? race : RACE_NORD);
    loadout_default();
}

static u8 spell_body_kind(const OskMagicSpell *s) {
    if (!s) return OSK_BODY_MAG_AIMED_CONC;
    const int conc = s->cast_type == OSK_CAST_CONCENTRATION;
    const int self = s->delivery == OSK_DELIVERY_SELF;
    if (conc) {
        if (self) {
            for (u32 i = 0; i < s->effect_count; i++)
                if (!s->effects[i].skipped && s->effects[i].archetype == OSK_MGEF_ARCH_ACCUMULATE_MAGNITUDE)
                    return OSK_BODY_MAG_WARD;
            return OSK_BODY_MAG_SELF_CONC;
        }
        return OSK_BODY_MAG_AIMED_CONC;
    }
    return self ? OSK_BODY_MAG_SELF_FF : OSK_BODY_MAG_AIMED_FF;
}

static void body_hands(void) {
    OskBodyMagicHand hands[OSK_MAGIC_HANDS];
    memset(hands, 0, sizeof hands);
    for (int h = 0; h < OSK_MAGIC_HANDS; h++) {
        const OskMagicCaster *c = &M.m.hand[h];
        if (M.equipped[h] < 0 || !c->spell) continue;
        hands[h].kind = spell_body_kind(c->spell);
        switch (c->state) {
        case OSK_MAGIC_ST_CHARGING: hands[h].state = OSK_BODY_MAG_CHARGING; break;
        case OSK_MAGIC_ST_READY: hands[h].state = OSK_BODY_MAG_READY; break;
        case OSK_MAGIC_ST_CASTING: hands[h].state = OSK_BODY_MAG_CASTING; break;
        case OSK_MAGIC_ST_RELEASE: hands[h].state = OSK_BODY_MAG_RELEASE; break;
        default: hands[h].state = OSK_BODY_MAG_IDLE; break;
        }
        hands[h].t = c->t;
    }
    osk_body_set_magic_state(hands);
}

static void equip(int hand, int idx) {
    if (idx >= 0 && !osk_magic_equip(&M.m, hand, &M.spells[idx])) {
        OSK_LOGW("magic: %s cannot go in the %s hand", M.spells[idx].name, hand ? "right" : "left");
        return;
    }
    if (idx < 0) osk_magic_equip(&M.m, hand, NULL);
    M.equipped[hand] = idx;
    body_hands();
    OSK_LOGI("magic: %s hand = %s", hand ? "right" : "left", idx >= 0 ? M.spells[idx].name : (hand ? "sword" : "shield"));
}

static void loadout_default(void) {
    equip(0, -1);
    equip(1, -1);
    shout_equip(0);
    OskMagicSave s;
    memset(&s, 0, sizeof s);
    osk_magic_save_apply(&M.m, &s, NULL);
}

/* ------------------------------------------------------------------ init */
static void automagic_load(const char *root) {
    char path[512], buf[96];
    OskFile f;
    snprintf(path, sizeof path, "%sautomagic.txt", root ? root : "");
#if defined(OSK_HOST)
    const char *env = getenv("OSK_AUTOMAGIC"); /* osk-sim: same content as the file, no file in the shared data dir */
    if (env) {
        snprintf(buf, sizeof buf, "%s", env);
    } else
#endif
    {
        if (osk_file_open(&f, path) != OSK_OK) return;
        s64 n = osk_file_read_at(&f, 0, buf, sizeof buf - 1);
        osk_file_close(&f);
        buf[n > 0 ? n : 0] = 0;
    }
    char name[32] = "all";
    float step = 20.f;
    sscanf(buf, "%31s %f", name, &step);
    M.autoplay = 1;
    M.auto_all = !strcmp(name, "all");
    M.auto_sc = SC_FLAMES;
    for (u32 i = 0; i < SC_COUNT; i++)
        if (!strcmp(name, kScenario[i])) M.auto_sc = i;
    M.auto_step = step > 3.f ? step : 20.f;
    M.auto_equipped_sc = -1;
    OSK_LOGI("magic: automagic %s (%.0f s per step)", M.auto_all ? "all" : kScenario[M.auto_sc], (double)M.auto_step);
}

void app_magic_init(const AppMagicInit *in) {
    memset(&M, 0, sizeof M);
    M.equipped[0] = M.equipped[1] = -1;
    M.pav = in->player_av;
    M.on_hit = in->on_hit;
    M.on_cast = in->on_cast;
    M.on_effect = in->on_effect;
    M.on_equip_shout = in->on_equip_shout;
    M.shout_words = in->shout_words;
    M.on_shout = in->on_shout;
    M.cur_shout = -1;
    M.audio_ok = in->audio_ok;
    OskMagicGmst g;
    osk_magic_gmst_defaults(&g);
    OskRecLookup gt;
    if (osk_rec_lookup_open(&gt, OSK_FOURCC('G', 'M', 'S', 'T'))) {
        for (u32 i = 0; i < osk_magic_gmst_count(); i++) {
            OskRecGmst r;
            const char *nm = osk_magic_gmst_name(i);
            if (osk_rec_lookup_row(&gt, osk_rec_edid_hash(nm), &r, sizeof r) && r.type == 'f') osk_magic_gmst_set(&g, nm, r.v.f);
        }
        osk_rec_lookup_close(&gt);
    }
    OskMagicHooks h = {NULL, h_target, h_hit, h_raycast, h_sound, h_sound_stop, h_skill, h_cast, h_effect};
    osk_magic_init(&M.m, &h, &g);
    if (!osk_magic_data_open(&M.data)) {
        OSK_LOGW("magic: records.osk has no magic tables (records v1.5 needed): magic off");
        return;
    }
    osk_rec_lookup_open(&M.npc, OSK_FOURCC('N', 'P', 'C', '_'));
    osk_rec_lookup_open(&M.race, OSK_FOURCC('R', 'A', 'C', 'E'));
    load_player_base_spells();
    for (int i = 0; i < MAX_SHOUTS; i++) { /* T-QUEST6: the main quest's shouts */
        OskRecShou sr;
        M.shout_ok[i] = (u8)osk_magic_load_shout(&M.data, kShouts[i], &M.shouts[i]);
        if (M.shout_ok[i] && osk_rec_lookup_row(&M.data.shou, kShouts[i], &sr, sizeof sr))
            memcpy(M.shout_woops[i], sr.words, sizeof M.shout_woops[i]);
        M.have_shout |= M.shout_ok[i];
    }
    /* skills: the player's (app_skills, T-SKILLS); abilities, powers, resistances & racial starting spell from RACE */
    app_magic_set_race(in->player_race ? in->player_race : RACE_NORD);
    OskMagicFxConfig fc;
    osk_magic_fx_default_config(&fc);
    osk_magic_fx_init(in->gpu, &fc);
    automagic_load(in->data_root);
    M.ok = 1;
    loadout_default();
    for (u32 i = 0; i < M.spell_n; i++) {
        const OskMagicSpell *s = &M.spells[i];
        OSK_LOGI("magic: %08x %-12s cost %.0f -> %.1f (skill %.0f) %s/%s charge %.2f fx %u proj %08x type %u light %.0f",
                 (unsigned)s->form_id, s->name, (double)s->base_cost,
                 (double)osk_magic_skill_cost(s->base_cost, school_skill(s->skill), &M.m.gmst), (double)school_skill(s->skill),
                 s->cast_type == OSK_CAST_CONCENTRATION ? "conc" : "ff", s->delivery == OSK_DELIVERY_SELF ? "self" : "aimed",
                 (double)s->charge_time, s->fx, (unsigned)s->proj.form, s->proj.type,
                 (double)(s->effect_light.radius > 0.f ? s->effect_light.radius : s->proj.light.radius));
    }
    for (int i = 0; i < MAX_SHOUTS; i++)
        if (M.shout_ok[i])
            OSK_LOGI("magic: shout %s (%s %s %s) recovery %.0f/%.0f/%.0f s", M.shouts[i].name, M.shouts[i].words[0],
                     M.shouts[i].words[1], M.shouts[i].words[2], (double)M.shouts[i].recovery[0],
                     (double)M.shouts[i].recovery[1], (double)M.shouts[i].recovery[2]);
    OSK_LOGI("magic: %u spells, %u GMSTs from records, skills alt %.0f des %.0f res %.0f, player resist frost %.0f%%",
             M.spell_n, M.m.gmst.loaded, (double)school_skill(OSK_AVI_ALTERATION), (double)school_skill(OSK_AVI_ALTERATION + 2),
             (double)school_skill(OSK_AVI_RESTORATION),
             (double)M.player_res[OSK_MAGIC_RES_FROST]);
}

void app_magic_shutdown(void) {
    if (!M.data.ok && !M.ok) return;
    for (u32 i = 0; i < RES_CACHE; i++) /* T-P4: list reads in flight write into M.rc */
        if (M.rc[i].pending && M.rc[i].sid && osk_stream_cancel(M.rc[i].sid) == 0)
            for (int spin = 0; M.rc[i].pending && spin < 100000; spin++) osk_stream_pump(1000);
    osk_magic_cancel(&M.m);
    osk_body_set_magic_hands(0, 0);
    osk_magic_fx_shutdown();
    osk_rec_lookup_close(&M.npc);
    osk_rec_lookup_close(&M.race);
    osk_magic_data_close(&M.data);
    M.ok = 0;
}

int app_magic_autoplay(void) { return M.autoplay; }
const OskMagic *app_magic_state(void) { return &M.m; }

int app_magic_shout_is_fire(u32 form) {
    static struct { u32 form; u8 fire; } cache[8];
    static u32 next;
    static OskMagicShout sh; /* scratch: a few KiB, read once per shout */
    for (u32 i = 0; i < 8; i++) if (cache[i].form == form) return cache[i].fire;
    if (!M.data.ok || !osk_magic_load_shout(&M.data, form, &sh)) return 1;
    int fire = 0;
    for (u32 l = 0; l < 3 && !fire; l++)
        for (u32 e = 0; e < sh.spells[l].effect_count && !fire; e++)
            fire = osk_magic_resist_index(sh.spells[l].effects[e].resist_av) == OSK_MAGIC_RES_FIRE;
    cache[next & 7].form = form, cache[next & 7].fire = (u8)fire, next++;
    OSK_LOGI("magic: shout %08x (%s) %s", (unsigned)form, sh.name, fire ? "breathes fire" : "has no fire");
    return fire;
}

/* ------------------------------------------------------------------ menu */
static u32 menu_count(void) { return M.spell_n + shout_menu_n() + 1u; } /* spells, shouts, sword+shield */

void app_magic_menu_toggle(void) {
    if (!M.ok) return;
    M.menu = !M.menu;
    if (M.menu) {
        osk_magic_cancel(&M.m);
        body_hands();
    }
    OSK_LOGI("magic: menu %s", M.menu ? "open" : "closed");
}
int app_magic_menu_open(void) { return M.menu; }

static u32 spell_list(OskUiSpell *out, u32 cap) {
    u32 n = 0;
    if (!M.ok) return 0;
#define ADD(...) do { if (n < cap) out[n++] = (OskUiSpell){__VA_ARGS__}; } while (0)
    for (u32 i = 0; i < M.spell_n; i++) {
        const int l = M.equipped[0] == (int)i, r = M.equipped[1] == (int)i;
        ADD(.form = M.spells[i].form_id, .kind = OSK_UI_SPELL, .equip = (u8)(l && r ? 4 : l ? 2 : r ? 3 : 0),
            .cost = osk_magic_skill_cost(M.spells[i].base_cost, school_skill(M.spells[i].skill), &M.m.gmst));
    }
    for (u32 i = 0; i < M.power_n; i++) ADD(.form = M.powers[i], .kind = OSK_UI_POWER, .equip = power_on() && M.power.form_id == M.powers[i]);
    for (int i = 0; i < MAX_SHOUTS; i++) {
        if (!shout_listed(i)) continue;
        const int w = shout_words_of(i);
        ADD(.form = M.shouts[i].form_id, .kind = OSK_UI_SHOUT, .equip = M.m.shout == &M.shouts[i], .words = (u8)(w < 0 ? 3 : w));
    }
    for (u32 i = 0; i < M.ability_n; i++) ADD(.form = M.abilities[i], .kind = OSK_UI_ACTIVE);
    for (u32 i = 0; i < OSK_MAGIC_MAX_ACTIVE; i++)
        if (M.m.active[i].remaining > 0.f && !M.m.active[i].target) ADD(.form = M.m.active[i].spell, .kind = OSK_UI_ACTIVE, .left = M.m.active[i].remaining);
#undef ADD
    return n;
}

static void spell_select(u32 form, int left) {
    if (!M.ok) return;
    for (int i = 0; i < MAX_SHOUTS; i++)
        if (M.shout_ok[i] && M.shouts[i].form_id == form) {
            shout_equip_i(i, 1);
            return;
        }
    for (u32 i = 0; i < M.power_n; i++)
        if (M.powers[i] == form) {
            power_equip(form);
            return;
        }
    const int i = spell_index(form), hand = left ? 0 : 1;
    if (i >= 0) equip(hand, M.equipped[hand] == i ? -1 : i);
}

const OskUiMagic *osk_app_ui_magic(void) {
    static const OskUiMagic m = {spell_list, spell_select};
    return &m;
}

void app_magic_weapon_taken(void) {
    if (M.ok && M.equipped[1] >= 0) equip(1, -1);
}

static void menu_input(const OskInput *in) {
    u32 n = menu_count(), p = in->pressed;
    if (p & OSK_BTN_UP) M.menu_sel = (M.menu_sel + (int)n - 1) % (int)n;
    if (p & OSK_BTN_DOWN) M.menu_sel = (M.menu_sel + 1) % (int)n;
    int sel = M.menu_sel;
    int is_spell = sel < (int)M.spell_n, shout_i = is_spell ? -1 : shout_menu_index((u32)(sel - (int)M.spell_n));
    if (p & (OSK_BTN_L | OSK_BTN_R | OSK_BTN_CROSS)) {
        int hand = (p & OSK_BTN_L) ? 0 : 1;
        if (is_spell) equip(hand, sel);
        else if (shout_i >= 0) shout_equip_i(shout_i, 1);
        else { equip(0, -1); equip(1, -1); }
    }
    if (p & (OSK_BTN_CIRCLE | OSK_BTN_START)) app_magic_menu_toggle();
}

/* ------------------------------------------------------------------ input */
static void automagic_input(OskInput *in, const OskGameSettings *s, f32 dt, int ready) {
    M.auto_t += dt;
    in->buttons &= ~(s->btn_attack | s->btn_block);
    in->pressed &= ~(s->btn_attack | s->btn_block);
    if (M.auto_t < 6.f) return;
    u32 sc = M.auto_all ? (u32)((M.auto_t - 6.f) / M.auto_step) % SC_COUNT : M.auto_sc;
    if ((int)sc != M.auto_equipped_sc) { /* equip for the step */
        M.auto_equipped_sc = (int)sc;
        M.auto_phase_t = 0.f;
        M.auto_candle_done = 0;
        M.freezes = 0;
        static const u32 right[SC_COUNT] = {SPL_FLAMES, SPL_SPARKS, SPL_FIREBOLT, SPL_FLAMES, 0, SPL_CANDLELIGHT};
        equip(1, right[sc] ? spell_index(right[sc]) : -1);
        equip(0, sc == SC_HEALING ? spell_index(SPL_HEALING) : -1);
        OSK_LOGI("magic: automagic step %s", kScenario[sc]);
    }
    M.auto_phase_t += dt;
    f32 t = M.auto_phase_t;
    int near = M.target_dist < 900.f;
    if (M.target_dist < 450.f) in->ly = 0.f; /* stand off: streams and bolts stay in view */
    if (!ready) return; /* autoplay raises the hands first (SQUARE press) */
    switch (sc) {
    case SC_FLAMES:
    case SC_SPARKS: if (near && fmodf(t, 3.f) < 1.f) in->buttons |= s->btn_attack; break; /* 1 s bursts */
    case SC_FIREBOLT: if (near && fmodf(t, 1.8f) < 0.8f) in->buttons |= s->btn_attack; break;
    case SC_HEALING:
        if (fmodf(t, 6.f) < 3.f) in->buttons |= s->btn_block; /* heal 3 s, flames 2 s */
        else if (near && fmodf(t, 6.f) < 5.f) in->buttons |= s->btn_attack;
        break;
    case SC_FORCE: /* full shout (Fus Ro Dah: auto-fires at the third word) whenever ready, Fus when ready again */
        if (near && M.m.shout_cooldown <= 0.f && M.sq_down != 2) M.sq_t = SHOUT_TAP_S, M.sq_down = 2;
        break;
    case SC_CANDLE:
        if (!M.auto_candle_done && t > 1.f) {
            if (t < 2.f) in->buttons |= s->btn_attack; /* charge 0.5 s, release at 2 s, switch to Flames at 2.5 s */
            else if (t >= 2.5f) M.auto_candle_done = 1, equip(1, spell_index(SPL_FLAMES));
        } else if (M.auto_candle_done && near && fmodf(t, 5.f) < 3.f) in->buttons |= s->btn_attack;
        break;
    }
}

void app_magic_filter_input(OskInput *in, const OskGameSettings *s, f32 dt, int ready, int autoplay) {
    if (!M.ok || !in) return;
    if (M.menu) {
        menu_input(in);
        in->buttons = in->pressed = 0;
        in->lx = in->ly = in->rx = in->ry = 0.f;
        M.held[0] = M.held[1] = M.shout_held = 0;
        M.sq_down = 0, M.sq_t = 0.f;
        return;
    }
    if (M.autoplay) automagic_input(in, s, dt, ready);
    /* spell hands: R / L cast instead of attack / block; pressing one with the hands down raises them first */
    u32 mask = 0;
    for (int h = 0; h < OSK_MAGIC_HANDS; h++) {
        u32 b = h ? s->btn_attack : s->btn_block;
        M.held[h] = M.equipped[h] >= 0 && (in->buttons & b);
        if (M.equipped[h] >= 0) {
            if ((in->pressed & b) && !ready) in->pressed |= s->btn_ready;
            mask |= b;
        }
    }
    /* SQUARE: tap = draw / sheathe (on release), hold = shout. automagic: autoplay's SQUARE (draw) passes through and
     * only the scripted hold (sq_down 2) shouts. */
    if (M.have_shout && M.m.shout) {
        if (M.autoplay || autoplay) { /* scripted input (G1 autocombat holds SQUARE to draw): no shout from SQUARE */
            if (M.sq_down == 2 && (M.sq_t += dt) > 2.f) M.sq_down = 0, M.sq_t = 0.f;
        } else if (in->buttons & s->btn_ready) {
            if (!M.sq_down) M.sq_t = 0.f;
            M.sq_down = 1;
            M.sq_t += dt;
            in->buttons &= ~s->btn_ready;
            in->pressed &= ~s->btn_ready;
        } else if (M.sq_down) {
            if (M.sq_t < SHOUT_TAP_S) in->pressed |= s->btn_ready; /* tap: draw / sheathe */
            M.sq_down = 0;
            M.sq_t = 0.f;
        }
        M.shout_held = M.sq_down && M.sq_t >= SHOUT_TAP_S;
    }
    in->buttons &= ~mask;
    in->pressed &= ~mask;
}

/* ------------------------------------------------------------------ frame */
static void merge_lights(OskFrameView *v, f32 fade) {
    f32 ml[4][8];
    u32 n = osk_magic_lights(&M.m, ml, 3); /* up to 3 magic lights; at least one world light slot stays */
    M.lights = n;
    if (n > M.peak_lights) M.peak_lights = n;
    if (!n) return;
    f32 k = fade <= 0.f ? 1.f : fade >= 1.f ? 0.f : 1.f - fade;
    u32 world = v->point_light_count;
    u32 keep = world + n <= 4 ? world : 4 - n; /* world lights are sorted by priority: drop the tail */
    for (u32 i = 0; i < n; i++) {
        for (int c = 4; c < 7; c++) ml[i][c] *= k;
        memcpy(v->point_lights[keep + i], ml[i], sizeof ml[i]);
        v->point_lights[keep + i][8] = 0.f;
    }
    v->point_light_count = keep + n;
    for (u32 i = 0; v->light_sets && i < n && v->light_set_count < OSK_VIEW_LIGHTS; i++) { /* T-LIGHTSETS */
        ml[i][7] = -1.f; /* moving */
        v->light_set[v->light_set_count][8] = 0.f;
        memcpy(v->light_set[v->light_set_count++], ml[i], sizeof ml[i]);
    }
}

/* ---- issue #4: the game's own art for spells (app/fx_art.h): the casting art in a readied hand, the projectile's model
 * along a stream (Flames, Frostbite) or on a missile in flight, the impact set's model where a stream or missile lands,
 * the explosion's model where one bursts. A spell with art has magic_fx's stand-in glow turned off (OSK_MAGIC_ART_ON). */
static struct {
    OskArtId hand[OSK_MAGIC_HANDS], stream[OSK_MAGIC_HANDS];
    const OskMagicSpell *hand_spell[OSK_MAGIC_HANDS], *stream_spell[OSK_MAGIC_HANDS];
    f32 hit_t[OSK_MAGIC_HANDS];
    OskArtId proj[OSK_MAGIC_MAX_PROJ];
    const OskMagicSpell *proj_spell[OSK_MAGIC_MAX_PROJ];
    f32 proj_age[OSK_MAGIC_MAX_PROJ];
} MA;
static const OskArtTime kArtImpact = {0.f, 0.f, 0.5f, 0.f}, kArtBurst = {0.f, 0.f, 1.0f, 0.f};

static void art_check(const OskMagicSpell *cs) {
    OskMagicSpell *s = (OskMagicSpell *)cs; /* ours (M.spells, M.shouts, M.power) */
    if (!s || (s->art & OSK_MAGIC_ART_CHECKED)) return;
    const int on = osk_art_has(s->art_hand) || osk_art_has(s->art_proj);
    s->art = (u8)(OSK_MAGIC_ART_CHECKED | (on ? OSK_MAGIC_ART_ON : 0));
    OSK_LOGI("magic: %s art %s (hand %d, projectile %d, impact %d, explosion %d)", s->name, on ? "from the game's models" : "stand-in glow",
             osk_art_has(s->art_hand), osk_art_has(s->art_proj), osk_art_has(s->art_impact), osk_art_has(s->art_expl));
}
static void art_burst(u64 model, const f32 pos[3], const f32 dir[3], f32 life, const OskArtTime *t) {
    if (!model) return;
    f32 m[12];
    const f32 back[3] = {-dir[0], -dir[1], -dir[2]}; /* impact models face out of what was struck: +Z */
    osk_art_frame_at(m, pos, back, 2);
    osk_art_start(model, m, life, t);
}
static void art_hold(OskArtId *id, const OskMagicSpell **cur, const OskMagicSpell *s, u64 model, const f32 m[12]) {
    if (*id && (*cur != s || !osk_art_alive(*id))) osk_art_stop(*id), *id = 0;
    if (!model) return;
    if (*id) osk_art_move(*id, m);
    else *id = osk_art_start(model, m, 0.f, NULL), *cur = s;
}
static void art_release(OskArtId *id) {
    if (*id) osk_art_stop(*id), *id = 0;
}
static void art_frame(const OskMagic *m, int ready) {
    for (int h = 0; h < OSK_MAGIC_HANDS; h++) {
        const OskMagicCaster *c = &m->hand[h];
        const OskMagicSpell *s = c->spell;
        const int on = s && (s->art & OSK_MAGIC_ART_ON);
        f32 w[12];
        if (on) osk_art_frame_at(w, c->origin, c->dir, 1);
        if (on && (ready || c->state != OSK_MAGIC_ST_IDLE)) art_hold(&MA.hand[h], &MA.hand_spell[h], s, s->art_hand, w);
        else art_release(&MA.hand[h]);
        const int stream = on && c->state == OSK_MAGIC_ST_CASTING && s->cast_type == OSK_CAST_CONCENTRATION &&
                           s->delivery != OSK_DELIVERY_SELF && !(s->proj.type & OSK_PROJ_BEAM);
        if (stream) art_hold(&MA.stream[h], &MA.stream_spell[h], s, s->art_proj, w);
        else art_release(&MA.stream[h]);
        /* where a stream or a beam lands: the impact, a few times a second */
        const f32 range = s ? (s->delivery == OSK_DELIVERY_CONTACT ? 192.f : (s->proj.range > 0.f ? s->proj.range : 1024.f)) : 0.f;
        MA.hit_t[h] -= 1.f / 60.f;
        if (on && c->state == OSK_MAGIC_ST_CASTING && s->delivery != OSK_DELIVERY_SELF && c->stream_len > 1.f &&
            c->stream_len < range - 1.f && MA.hit_t[h] <= 0.f) {
            MA.hit_t[h] = 0.15f;
            f32 p[3];
            for (int k = 0; k < 3; k++) p[k] = c->origin[k] + c->dir[k] * c->stream_len;
            art_burst(s->art_impact, p, c->dir, 0.3f, &kArtImpact);
        }
    }
    for (u32 i = 0; i < OSK_MAGIC_MAX_PROJ; i++) {
        const OskMagicProjectile *p = &m->proj[i];
        const int on = p->live && p->spell && (p->spell->art & OSK_MAGIC_ART_ON);
        if (MA.proj[i] && (!p->live || p->spell != MA.proj_spell[i] || p->age < MA.proj_age[i])) { /* it ended */
            art_release(&MA.proj[i]);
            const OskMagicSpell *e = MA.proj_spell[i];
            if (!p->live && p->struck && e) {
                if (e->art_expl) art_burst(e->art_expl, p->pos, p->dir, 0.6f, &kArtBurst);
                else art_burst(e->art_impact, p->pos, p->dir, 0.4f, &kArtImpact);
            }
        }
        if (on) {
            f32 w[12];
            osk_art_frame_at(w, p->pos, p->dir, 1);
            art_hold(&MA.proj[i], &MA.proj_spell[i], p->spell, p->spell->art_proj, w);
        }
        MA.proj_age[i] = p->live ? p->age : 0.f;
    }
}

void app_magic_frame(const AppMagicFrame *f, OskFrameView *view, OskDrawList *draws) {
    if (!M.ok) return;
    OSK_ZONE_BEGIN("magic");
    u64 t0 = osk_time_us();
    M.frame++;
    M.col = (const OskCollisionWorld *)f->col;
    /* T-QUEST5: words unlocked by the quests (Game.UnlockWord) reach the voice slot */
    if ((M.frame % 30u) == 0 && M.cur_shout >= 0 && M.m.shout == &M.shouts[M.cur_shout] && shout_words_now() != M.shout_words_n)
        shout_equip(0);
    /* targets: actor capsules (ids = refs); resistances cached on first sight */
    u32 n = f->cap_n < OSK_MAGIC_MAX_TARGETS ? f->cap_n : OSK_MAGIC_MAX_TARGETS;
    M.cap_n = n;
    M.target_dist = 1e9f;
    for (u32 i = 0; i < n; i++) {
        M.cap_ref[i] = f->cap_ref[i];
        M.cap_npc[i] = f->caps[i].id;
        npc_resist_cache(f->cap_ref[i], f->caps[i].id);
        OskCombatant *c = osk_combatant_get(f->cap_ref[i]);
        if (c && !(c->flags & OSK_CBT_F_DEAD)) {
            f32 dx = f->caps[i].feet[0] - f->feet[0], dy = f->caps[i].feet[1] - f->feet[1], d = sqrtf(dx * dx + dy * dy);
            if (d < M.target_dist) M.target_dist = d;
        }
    }
    osk_magic_set_targets(&M.m, f->caps, f->cap_ref, n);
    if (f->dead && (M.m.hand[0].state || M.m.hand[1].state)) osk_magic_cancel(&M.m);
    OskMagicFrameIn in;
    memset(&in, 0, sizeof in);
    in.dt = f->dt;
    if (M.freeze_t > 0.f) M.freeze_t -= f->dt, in.dt = 0.f;
    int ctl = f->controllable && !f->dead;
    in.held[0] = (u8)(ctl && M.held[0]);
    in.held[1] = (u8)(ctl && M.held[1]);
    in.shout_held = (u8)(ctl && M.shout_held);
    in.ready = (u8)f->ready;
    for (int h = 0; h < OSK_MAGIC_HANDS; h++) {
        if (osk_body_hand_pos(h, in.hand[h])) continue;
        f32 side = h ? 18.f : -18.f; /* no rig: in front of the eye */
        for (int k = 0; k < 3; k++) in.hand[h][k] = f->eye[k] + f->fwd[k] * 40.f + f->right[k] * side;
        in.hand[h][2] -= 25.f;
    }
    memcpy(in.aim_origin, f->eye, sizeof in.aim_origin);
    memcpy(in.aim_dir, f->fwd, sizeof in.aim_dir);
    memcpy(in.caster_pos, f->feet, sizeof in.caster_pos);
    in.caster_heading = f->heading;
    in.caster_height = f->eye_height;
    for (int k = 0; k < 5; k++) in.skill[k] = app_skill_value(OSK_AVI_ALTERATION + k); /* T-SKILLS */
    in.caster_av = M.pav;
    for (int h = 0; h < OSK_MAGIC_HANDS; h++) art_check(M.m.hand[h].spell);
    if (M.m.shout) for (int k = 0; k < 3; k++) art_check(&M.m.shout->spells[k]);
    osk_magic_update(&M.m, &in);
    body_hands();
    art_frame(&M.m, in.ready);
    { /* loose things: a shout's wave throws what its front passes, a bolt knocks what it strikes, a blast scatters */
        static f32 travel[OSK_MAGIC_MAX_PROJ];
        static u8 live[OSK_MAGIC_MAX_PROJ];
        for (u32 i = 0; i < OSK_MAGIC_MAX_PROJ; i++) {
            const OskMagicProjectile *p = &M.m.proj[i];
            if (p->live && !live[i]) travel[i] = 0.f;
            if ((p->live || live[i]) && p->spell) {
                const OskMagicSpell *s = p->spell;
                f32 push = 0.f; /* the stagger's knockback speed (magic.c: magnitude * impact force * 8) */
                for (u32 e = 0; e < s->effect_count; e++)
                    if (s->effects[e].archetype == OSK_MGEF_ARCH_STAGGER)
                        push = fmaxf(push, s->effects[e].magnitude * (s->proj.impact_force > 0.f ? s->proj.impact_force : 10.f) * 8.f);
                if (p->kind == 1 && push > 0.f) {
                    const f32 half = (s->proj.cone_spread > 0.f ? s->proj.cone_spread : 15.f) * 0.0174533f;
                    app_phys_wave(p->origin, p->dir, travel[i], p->travelled, half, push * 2.5f, push * 0.6f);
                } else if (p->kind == 0 && !p->live && live[i] && p->struck) {
                    const f32 sp = s->proj.speed > 0.f ? s->proj.speed : 1500.f;
                    if (s->art_expl) app_phys_blast(p->pos, 192.f, NULL, 520.f + push, 220.f);
                    else {
                        const f32 v[3] = {p->dir[0] * sp * 0.15f, p->dir[1] * sp * 0.15f, p->dir[2] * sp * 0.15f};
                        app_phys_hit(p->pos, v, 28.f);
                    }
                }
                travel[i] = p->travelled;
            }
            live[i] = p->live;
        }
    }
    /* issue #4: the player's shout words (VoicePowers lines of their race's voice type), as in the original: a held shout
     * says its first word drawn out ("Fus...") as it passes the second word, the release says the rest */
    if (M.m.shout_hold <= 0.f) M.shout_long_said = 0;
    else if (!M.shout_long_said && M.m.shout_hold >= OSK_MAGIC_SHOUT_WORD2_S && M.m.shout && M.m.shout_cooldown <= 0.f &&
             M.m.shout->word_count >= 2 && M.m.words_known >= 2) {
        M.shout_long_said = 1;
        osk_dialogue_shout_say(0x14u /* the player */, M.m.shout->form_id, OSK_SHOUT_BEGIN_LONG);
    }
    if (M.m.shouts != M.shouts_seen) { /* T-QUEST6: a shout left the voice slot: its own effect (sprint, rend, sky) */
        M.shouts_seen = M.m.shouts;
        u32 lv = M.m.shout_level_last, reached[16], nr = 0;
        if (M.m.shout && lv >= 1 && lv <= 3) {
            static const int kTopic[3] = {OSK_SHOUT_BEGIN, OSK_SHOUT_RELEASE, OSK_SHOUT_RELEASE_LONG};
            osk_dialogue_shout_say(0x14u /* the player */, M.m.shout->form_id, kTopic[lv - 1]);
        }
        if (M.m.shout && M.on_shout && lv >= 1 && lv <= 3) 
            nr = M.on_shout(M.m.shout->form_id, lv, M.m.shout->spells[lv - 1].form_id, in.aim_dir, reached, 16);
        const OskMagicSpell *sp = nr ? &M.m.shout->spells[lv - 1] : NULL;
        for (u32 r = 0; r < nr && M.on_effect; r++)
            for (u32 e = 0; e < sp->effect_count; e++)
                M.on_effect(reached[r], sp->form_id, sp->effects[e].mgef); /* conditioned ones too: the quest checks them */
    }
    { /* T-HUD2: a hand fizzle (not enough magicka) flashes the magicka bar; a fizzle that no hand made is a shout
       * pressed while it recharges (osk_magic shout path) and flashes the shout meter */
        u32 hand_fz = 0;
        for (int h = 0; h < OSK_MAGIC_HANDS; h++) hand_fz += M.m.hand[h].fizzled;
        u32 d = M.m.st.fizzles - M.fizzles_seen;
        M.fizzles_seen = M.m.st.fizzles;
        if (hand_fz) M.ev_magicka = 1;
        if (d > hand_fz) M.ev_shout = 1;
    }
    { /* T-SKILLS: report school XP: at once for releases, about once a second while a concentration spell casts */
        int casting = M.m.hand[0].state == OSK_MAGIC_ST_CASTING || M.m.hand[1].state == OSK_MAGIC_ST_CASTING;
        M.skill_acc_t += in.dt;
        if (!casting || M.skill_acc_t >= 1.f) {
            for (int k = 0; k < 5; k++)
                if (M.skill_acc[k] > 0.f) app_skills_use(OSK_AVI_ALTERATION + k, M.skill_acc[k]), M.skill_acc[k] = 0.f;
            M.skill_acc_t = 0.f;
        }
    }
    osk_magic_fx_update(&M.m, in.dt);
    if (M.autoplay && M.freeze_t <= 0.f && M.freezes < 3) { /* automagic: hold the moment for the window captures */
        int mid = 0;
        for (u32 i = 0; i < OSK_MAGIC_MAX_PROJ; i++)
            mid |= M.m.proj[i].live && M.m.proj[i].kind == 0 && M.m.proj[i].travelled > 0.45f * M.target_dist && M.freezes == 0;
        if (M.freeze_pending && M.freeze_delay > 0.f) M.freeze_delay -= f->dt;
        if (mid || (M.freeze_pending && M.freeze_delay <= 0.f)) {
            M.freeze_pending = 0;
            M.freeze_t = 3.f;
            M.freezes++;
            OSK_LOGI("magic: automagic freeze 3 s (%s)", mid ? "projectile in flight" : "first contact");
        }
    }
    if (M.freeze_t > 0.f || M.freezes >= 3) M.freeze_pending = 0; /* contacts during a freeze do not queue another */
    osk_magic_fx_build_draws(view, draws);
    merge_lights(view, f->fade);
    M.frame_us = (u32)(osk_time_us() - t0);
    if (M.frame_us > M.frame_us_max) M.frame_us_max = M.frame_us;
    const OskMagicFxStats *fx = osk_magic_fx_stats();
    if (M.m.hand[0].state || M.m.hand[1].state || M.m.st.live_projectiles || fx->sprites) {
        M.busy_frames++;
        M.busy_us += M.frame_us;
        if (fx->draws > M.peak_draws) M.peak_draws = fx->draws;
        if (fx->tris > M.peak_tris) M.peak_tris = fx->tris;
        if (fx->est_px > M.peak_px) M.peak_px = fx->est_px;
    }
    if ((M.frame % g_osk_stats_period) == 2) OSK_LOGI("%s", app_magic_status());
    OSK_ZONE_END();
}

const char *app_magic_status(void) {
    const OskMagicStats *st = &M.m.st;
    const OskMagicFxStats *fx = osk_magic_fx_stats();
    snprintf(M.status, sizeof M.status,
             "magic: L %s R %s st %u/%u shout cd %.1f | casts %u fizz %u proj %u hit %u wave %u | active %u live %u | "
             "dmg %.0f heal %.0f | frame %u us max %u, busy %u frames avg %.1f us | fx draws %u tris %u px %.0f (-%u), "
             "peak %u/%u/%.0f | lights %u (max %u) light %.0f s | snd %u (-%u)",
             M.equipped[0] >= 0 ? M.spells[M.equipped[0]].name : "-", M.equipped[1] >= 0 ? M.spells[M.equipped[1]].name : "-",
             M.m.hand[0].state, M.m.hand[1].state, (double)M.m.shout_cooldown, st->casts, st->fizzles, st->projectiles_fired,
             st->projectile_hits, st->wave_hits, st->active, st->live_projectiles, (double)st->damage_dealt,
             (double)st->healed, M.frame_us, M.frame_us_max, M.busy_frames,
             M.busy_frames ? (double)M.busy_us / (double)M.busy_frames : 0.0, fx->draws, fx->tris, (double)fx->est_px,
             fx->dropped_budget, M.peak_draws, M.peak_tris, (double)M.peak_px, M.lights, M.peak_lights, (double)osk_magic_light_remaining(&M.m, NULL), M.sounds_played,
             M.sounds_missing);
    return M.status;
}

/* ------------------------------------------------------------------ HUD */
static void hud_text(OskHudList *l, int x, int y, u32 rgba, const char *s) {
    if (l->text_count >= OSK_HUD_MAX_TEXTS) return;
    OskHudText *t = &l->texts[l->text_count++];
    t->x = (s16)x, t->y = (s16)y, t->rgba = rgba;
    snprintf(t->text, sizeof t->text, "%s", s);
}
static void hud_rect(OskHudList *l, int x, int y, int w, int h, u32 rgba) {
    if (l->rect_count >= OSK_HUD_MAX_RECTS) return;
    OskHudRect *r = &l->rects[l->rect_count++];
    r->x = (s16)x, r->y = (s16)y, r->w = (s16)w, r->h = (s16)h, r->rgba = rgba;
}

void app_magic_hud(OskHudList *l) {
    if (!M.ok || !l) return;
    char b[64];
    if (M.menu) {
        u32 n = menu_count();
        int x = 300, y = 120, w = 360, h = 56 + (int)n * 20 + 24;
        hud_rect(l, x - 12, y - 12, w + 24, h, 0xC0101010u);
        hud_text(l, x, y, 0xff40e0ffu, "MAGIC");
        y += 28;
        for (u32 i = 0; i < n; i++, y += 20) {
            int sel = (int)i == M.menu_sel;
            const char *mark = "";
            if (i < M.spell_n) {
                int l_in = M.equipped[0] == (int)i, r_in = M.equipped[1] == (int)i;
                mark = l_in && r_in ? " [L R]" : l_in ? " [L]" : r_in ? " [R]" : "";
                snprintf(b, sizeof b, "%s %s%s", sel ? ">" : " ", M.spells[i].name, mark);
            } else if (shout_menu_index(i - M.spell_n) >= 0) {
                int si = shout_menu_index(i - M.spell_n);
                snprintf(b, sizeof b, "%s %s (shout)%s", sel ? ">" : " ", M.shouts[si].name, M.m.shout == &M.shouts[si] ? " [V]" : "");
            } else {
                snprintf(b, sizeof b, "%s Sword and shield%s", sel ? ">" : " ", M.equipped[0] < 0 && M.equipped[1] < 0 ? " [L R]" : "");
            }
            hud_text(l, x, y, sel ? 0xff40ffffu : 0xffc0c0c0u, b);
        }
        hud_text(l, x, y + 8, 0xff909090u, "L/R: hand  X: right  O/SELECT: close");
        return;
    }
    /* T-HUD2: the baked HUD draws the shout meter itself (app_magic_hud_state); the original HUD has no spell name
     * line, so neither is drawn over it */
    if (osk_hud_art()) return;
    /* equipped spells above the magicka (left) / stamina (right) bars, shout cooldown under the compass */
    if (M.equipped[0] >= 0) hud_text(l, 24, 500, 0xffe0e0e0u, M.spells[M.equipped[0]].name);
    if (M.equipped[1] >= 0) {
        const char *nm = M.spells[M.equipped[1]].name;
        hud_text(l, OSK_HUD_W - 24 - (int)strlen(nm) * OSK_HUD_GLYPH_W, 500, 0xffe0e0e0u, nm);
    }
    f32 p = osk_magic_shout_progress(&M.m);
    if (p > 0.f) {
        int w = 120, x = OSK_HUD_W / 2 - w / 2, y = 512;
        hud_rect(l, x - 1, y - 1, w + 2, 6, 0xA0303030u);
        hud_rect(l, x, y, (int)((1.f - p) * (f32)w), 4, 0xE0D0D0FFu);
    }
}

void app_magic_hud_state(AppMagicHudState *out) {
    memset(out, 0, sizeof *out);
    if (!M.ok) return;
    out->has_shout = M.have_shout && M.m.shout;
    f32 p = osk_magic_shout_progress(&M.m); /* > 0 while recharging, 1 - p = recharged */
    out->shout = p > 0.f ? 1.f - p : 1.f;
    out->flash_magicka = M.ev_magicka;
    out->shout_flash = M.ev_shout;
    M.ev_magicka = M.ev_shout = 0;
}

/* ------------------------------------------------------------------ save */
void app_magic_save(OskSaveWriter *w) {
    if (!M.ok) return;
    u32 known[MAX_SPELLS];
    for (u32 i = 0; i < M.spell_n; i++) known[i] = M.spells[i].form_id;
    OskMagicSave s;
    osk_magic_save_fill(&M.m, known, M.spell_n, &s);
    osk_save_put(w, OSK_SAVE_CHUNK_MAGIC, OSK_MAGIC_SAVE_VERSION, &s, (u32)sizeof s);
}

void app_magic_load(const OskSaveImage *img) {
    if (!M.ok) return;
    osk_magic_cancel(&M.m);
    M.menu = 0;
    equip(0, -1);
    equip(1, -1);
    M.spell_n = 0;
    M.race_spell = 0;
    load_player_base_spells();
    app_magic_set_race(M.player_race ? M.player_race : RACE_NORD);
    u32 sz = 0;
    const void *p = osk_save_find(img, OSK_SAVE_CHUNK_MAGIC, &sz, NULL);
    OskMagicSave s;
    if (!p) { loadout_default(); return; }
    if (!osk_magic_save_parse(p, sz, &s)) {
        OSK_LOGW("magic: MAGC chunk invalid (ignored, starting loadout)");
        loadout_default();
        return;
    }
    for (u32 i = 0; i < s.known_count; i++) { /* learnt spells beyond the starter set */
        OskRecSpel sp;
        if (s.known[i] && osk_rec_lookup_row(&M.data.spel, s.known[i], &sp, sizeof sp) && sp.type == OSK_SPEL_SPELL)
            spell_index(s.known[i]);
    }
    for (int h = 0; h < OSK_MAGIC_HANDS; h++) equip(h, s.equipped[h] ? spell_index(s.equipped[h]) : -1);
    { /* T-QUEST5: the words come from the quest state (resynced); T-QUEST6: any of the app's shouts */
        int si = -1;
        for (int i = 0; i < MAX_SHOUTS; i++) if (M.shout_ok[i] && s.shout == M.shouts[i].form_id) si = i;
        u32 pw = 0;
        for (u32 i = 0; i < M.power_n; i++)
            if (s.shout && s.shout == M.powers[i]) pw = s.shout;
        if (si >= 0) shout_equip_i(si, 0);
        else if (pw) power_equip(pw);
        else { M.cur_shout = -1; osk_magic_set_shout(&M.m, NULL, 0); }
    }
    int li = s.light_spell ? spell_index(s.light_spell) : -1;
    osk_magic_save_apply(&M.m, &s, li >= 0 ? &M.spells[li] : NULL);
    OSK_LOGI("magic: loaded MAGC (L %08x R %08x, shout %08x cd %.1f, light %.0f s, %u known)", (unsigned)s.equipped[0],
             (unsigned)s.equipped[1], (unsigned)s.shout, (double)s.shout_cooldown, (double)s.light_remaining, s.known_count);
}
