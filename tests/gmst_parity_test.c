/* Every game setting the engine keeps in a struct starts at the value Skyrim LE runs with (tests/skyrim_gmst_truth.inc:
 * Skyrim.esm / Update.esm, else the TESV.exe default). Records override the esm ones at run time; the exe-only ones live
 * on these defaults alone, so a wrong default there is a wrong game. The probe finds a setting's field by setting a
 * sentinel on a copy and looking for the four bytes that moved. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "combat/combat.h"
#include "game/crime.h"
#include "game/settings.h"
#include "game/stealth.h"
#include "magic/magic.h"

typedef struct Truth { const char *name; float value; int esm; } Truth;
static const Truth kTruth[] = {
#include "skyrim_gmst_truth.inc"
};

static const Truth *truth(const char *n) {
    for (size_t i = 0; i < sizeof kTruth / sizeof kTruth[0]; i++)
        if (!strcmp(kTruth[i].name, n)) return &kTruth[i];
    return NULL;
}

typedef int (*SetFn)(void *obj, const char *name, f32 v);
static int fails, checked, unknown;

/* the default of `name` in `def` (size bytes), read through the field `set` writes */
static int probe(const void *def, size_t size, SetFn set, const char *name, f32 *out) {
    unsigned char *a = malloc(size);
    memcpy(a, def, size);
    const f32 sentinel = 12345.678f;
    if (!set(a, name, sentinel)) { free(a); return 0; }
    int found = 0;
    for (size_t o = 0; o + 4 <= size && !found; o += 4) {
        f32 fv;
        int iv;
        memcpy(&fv, a + o, 4);
        memcpy(&iv, a + o, 4);
        if (fv == sentinel) memcpy(out, (const unsigned char *)def + o, 4), found = 1;
        else if (iv == 12345 || iv == 12346) {
            int d;
            memcpy(&d, (const unsigned char *)def + o, 4);
            *out = (f32)d, found = 1;
        }
    }
    free(a);
    return found;
}

/* Kept on purpose, and not loaded from the data: engine/game/stealth.c scores detection its own way, tuned on the
 * exe's 0.2 / -0.2; with Skyrim.esm's 0 a sunlit sneaker in heavy armour 3 m before a guard is never seen. */
static const char *const kKept[] = {"fSneakAlertMod", "fSneakSleepMod"};

static void check(const char *module, const void *def, size_t size, SetFn set, const char *name) {
    const Truth *t = truth(name);
    f32 v = 0.f;
    if (!t) { unknown++; return; } /* not a Skyrim setting (engine-only knob) */
    for (size_t i = 0; i < sizeof kKept / sizeof kKept[0]; i++)
        if (!strcmp(kKept[i], name)) return;
    if (!probe(def, size, set, name, &v)) return;
    checked++;
    if (getenv("OSK_GMST_LIST")) printf("%-9s %-40s %g\n", module, name, (double)v);
    const float tol = fabsf(t->value) * 1e-4f + 1e-6f;
    if (fabsf(v - t->value) > tol) {
        printf("FAIL %s %s: default %g, Skyrim %g (%s)\n", module, name, (double)v, (double)t->value, t->esm ? "esm" : "exe");
        fails++;
    }
}

static int set_combat(void *o, const char *n, f32 v) { return osk_combat_gmst_set(o, n, v); }
static int set_magic(void *o, const char *n, f32 v) { return osk_magic_gmst_set(o, n, v); }
static int set_crime(void *o, const char *n, f32 v) { return osk_crime_gmst_set(o, n, v); }
static int set_stealth(void *o, const char *n, f32 v) { return osk_stealth_gmst_set(o, n, v); }
static int set_settings(void *o, const char *n, f32 v) { return osk_game_settings_set_gmst(o, n, v); }

int main(void) {
    static OskCombatGmst cg;
    osk_combat_gmst_defaults(&cg);
    for (u32 i = 0; i < osk_combat_gmst_count(); i++) check("combat", &cg, sizeof cg, set_combat, osk_combat_gmst_name(i));
    static OskMagicGmst mg;
    osk_magic_gmst_defaults(&mg);
    for (u32 i = 0; i < osk_magic_gmst_count(); i++) check("magic", &mg, sizeof mg, set_magic, osk_magic_gmst_name(i));
    static OskStealthGmst sg;
    osk_stealth_gmst_defaults(&sg);
    for (u32 i = 0; osk_stealth_gmst_name(i); i++) check("stealth", &sg, sizeof sg, set_stealth, osk_stealth_gmst_name(i));
    static OskCrimeSys cs;
    osk_crime_init(&cs);
    static OskGameSettings gs;
    osk_game_settings_defaults(&gs);
    for (u32 i = 0; osk_game_settings_gmst_name(i); i++) check("settings", &gs, sizeof gs, set_settings, osk_game_settings_gmst_name(i));
    for (size_t i = 0; i < sizeof kTruth / sizeof kTruth[0]; i++) { /* the crime table takes names, no list */
        check("crime", &cs, sizeof cs, set_crime, kTruth[i].name);
    }
    printf("gmst parity: %d settings checked against Skyrim, %d failed, %d engine-only names\n", checked, fails, unknown);
    return fails ? 1 : 0;
}
