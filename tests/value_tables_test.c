/* What the player gets for what he does, case by case, against tests/value_reference.inc: worked out from the original's
 * records by scripts/value_reference.py, which knows nothing of the engine. The cases that need the converted records
 * (spells, races, ingredients) run where $OSK_REAL_DATA or ~/OpenSK-Vita-data has a records.osk and are left out elsewhere. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "asset/pak.h"
#include "game/skills.h"
#include "inventory/inventory.h"
#include "magic/magic_data.h"
#include "ui/ui_swf_int.h"

typedef struct Ref { const char *what, *name; double in[8], want; } Ref;
static const Ref kRef[] = {
#include "value_reference.inc"
};

static OskMagicData s_magic;
static OskRecLookup s_race;
static int s_data;
static f32 s_learnt;
static void learnt(int av, f32 xp) { s_learnt = av == OSK_AV_ALCHEMY ? xp : -1.f; }

/* 1 = *got is the engine's answer; 0 = needs the records; -1 = nobody answers this kind */
static int engine_value(const Ref *r, double *got) {
    const double *in = r->in;
    const int k = (int)in[0];
    OskPlayerSkills s;
    osk_skills_init(&s);
    OskSkillUsage u;
    osk_skill_usage_defaults(&u);
    f32 xp = 0.f;
#define IS(name) (!strcmp(r->what, name))
    if (IS("curve")) {
        const OskSkillCurve *c = &s.curve[k];
        const f32 v[4] = {c->use_mult, c->use_offset, c->improve_mult, c->improve_offset};
        *got = (double)v[(int)in[1]];
    } else if (IS("need")) {
        osk_skills_set_base(&s, k, (f32)in[1]);
        *got = (double)osk_skills_xp_needed(&s, k);
    } else if (IS("uses")) {
        int n = 0;
        for (; n < 1000000 && osk_skills_base(&s, k) < (f32)in[2]; n++) osk_skills_use(&s, k, (f32)in[1]);
        *got = n;
    } else if (IS("level")) {
        double sum = 0.;
        for (u32 l = 1; l <= (u32)k; l++) sum += (double)osk_skills_char_xp_for_level(&s.g, l);
        *got = sum;
    } else if (IS("leveled")) {
        for (int i = 0; i < k; i++)
            while (osk_skills_base(&s, i) < (f32)in[1]) osk_skills_add_xp(&s, i, osk_skills_xp_needed(&s, i));
        while (osk_skills_level_waiting(&s) && osk_skills_level_up(&s, 0)) {}
        *got = s.level;
    } else if (IS("training")) {
        *got = ui_train_cost((f32)in[0]);
    } else if (IS("lock_xp")) {
        osk_skill_action_base(&u, OSK_SKA_LOCK_PICKED, (f32)in[0], &xp), *got = (double)xp;
    } else if (IS("pickpocket_xp")) {
        osk_skill_action_base(&u, OSK_SKA_PICKPOCKET, (f32)in[0], &xp), *got = (double)xp;
    } else if (IS("make_xp")) {
        *got = (double)ui_smith_make_xp((s32)in[0], (u32)in[1]);
    } else if (IS("temper_xp")) {
        *got = (double)ui_smith_improve_xp((s32)in[0], (f32)in[1], (f32)in[2]);
    } else if (IS("struck")) {
        *got = osk_skills_hit_taken_av(0, (u32)in[0], (u32)in[1], (u32)in[2]);
    } else if (IS("race")) {
        OskRecRace row;
        u8 b[OSK_SKILL_COUNT];
        if (!s_data) return 0;
        if (!osk_rec_lookup_row(&s_race, (u32)in[0], &row, sizeof row)) return -1;
        osk_skills_race_boosts(row.skill_boosts, b);
        osk_skills_set_race(&s, (u32)in[0], b);
        *got = (double)osk_skills_base(&s, (int)in[1]);
    } else if (IS("spell_cost") || IS("spell_time") || IS("spell_xp")) {
        OskMagicSpell sp;
        if (!s_data) return 0;
        if (!osk_magic_load_spell(&s_magic, (u32)in[0], &sp)) return -1;
        *got = 0.;
        for (u32 i = 0; i < sp.effect_count; i++) *got += (double)sp.effects[i].xp;
        if (IS("spell_cost")) *got = (double)sp.base_cost;
        if (IS("spell_time")) *got = (double)sp.charge_time;
    } else if (IS("eaten_xp")) {
        if (!s_data) return 0;
        s_learnt = -1.f;
        osk_inv_add(osk_inv_player(), (u32)in[0], 1, 0);
        if (osk_inv_use((u32)in[0]) != OSK_OK) return -1;
        *got = (double)s_learnt;
    } else return -1;
    return 1;
}

int main(void) {
    char path[512];
    const char *e = getenv("OSK_REAL_DATA"), *home = getenv("HOME");
    if (e) snprintf(path, sizeof path, "%s/records.osk", e);
    else snprintf(path, sizeof path, "%s/OpenSK-Vita-data/records.osk", home ? home : ".");
    OskPak *pak = osk_pak_mount(path);
    s_data = pak && osk_magic_data_open(&s_magic) && osk_rec_lookup_open(&s_race, OSK_FOURCC('R', 'A', 'C', 'E')) && osk_items_init() == OSK_OK;
    osk_inv_set_learnt_fn(learnt);
    u32 bad = 0, ran = 0, left = 0;
    for (size_t i = 0; i < OSK_ARRAY_COUNT(kRef); i++) {
        const Ref *r = &kRef[i];
        double got = -1e9;
        const int has = engine_value(r, &got);
        if (!has) { left++; continue; }
        ran++;
        /* counts of blows: one more or less in a thousand is rounding; the rest to a float's five digits */
        const double slack = !strcmp(r->what, "uses") ? 1. + r->want * 0.001 : 1e-4 + fabs(r->want) * 2e-5;
        if (has < 0 || !(fabs(got - r->want) <= slack)) {
            if (bad++ < 60) printf("%s %s (%g, %g, %g): %s %g, Skyrim %g\n", r->what, r->name, r->in[0], r->in[1], r->in[2], has < 0 ? "no answer" : "engine", got, r->want);
        }
    }
    printf("value_tables_test: %u cases, %u wrong, %u left out%s\n", (unsigned)ran, (unsigned)bad, (unsigned)left, left ? " (no records.osk)" : "");
    if (pak) osk_pak_unmount(pak);
    return bad != 0;
}
