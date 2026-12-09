/* App glue for engine/chargen (T-CHARGEN): see app_chargen.h. */
#include "app/app_chargen.h"

#include <stdio.h>
#include <string.h>

#include "app/app.h"
#include "app/app_skills.h"
#include "asset/pak.h"
#include "core/log.h"
#include "game/player_body.h"
#include "platform/file.h"

static struct {
    int ready;
    OskCgLook look;
    OskCgBuilt built;
    u32 rev;
} C;

static void mount_opt(const char *root, const char *name) {
    char path[512];
    snprintf(path, sizeof path, "%s%s", root ? root : "", name);
    OskFile probe;
    if (osk_file_open(&probe, path) != OSK_OK) return; /* absent = no character creation */
    osk_file_close(&probe);
    if (osk_pak_mount(path)) OSK_LOGI("app: mounted %s", path);
}

void app_chargen_init(const char *data_root) {
    memset(&C, 0, sizeof C);
    mount_opt(data_root, "chargen.osk");
    mount_opt(data_root, "chargen_tex.osk");
    C.ready = osk_cg_init() == 0;
}

static void unalias(void) {
    for (u32 i = 0; i < C.built.count; i++) osk_body_alias_mesh(C.built.key[i], 0);
}

void app_chargen_shutdown(void) {
    unalias();
    osk_cg_built_release(&C.built);
    osk_cg_shutdown();
    memset(&C, 0, sizeof C);
}

void osk_app_set_player_look(const OskCgLook *l) {
    if (!C.ready) return;
    OskCgBuilt old = C.built; /* keep the old meshes referenced until the body has switched (no flash of nothing) */
    memset(&C.built, 0, sizeof C.built);
    if (l && osk_cg_look_valid(l)) {
        C.look = *l;
        osk_cg_build(&C.look, &C.built);
        for (u32 i = 0; i < C.built.count; i++) osk_body_alias_mesh(C.built.key[i], C.built.src_key[i]);
    } else {
        memset(&C.look, 0, sizeof C.look);
    }
    C.rev++;
    app_skills_set_race(C.look.race); /* T-SKILLS: the race's skill boosts (0 = the default race) */
    osk_app_refresh_body(); /* switches the body to the new keys (the old ones are released by the body) */
    for (u32 i = 0; i < old.count; i++) osk_body_alias_mesh(old.key[i], 0);
    osk_cg_built_release(&old);
}

const OskCgLook *osk_app_player_look(void) { return C.look.race ? &C.look : NULL; }
const OskCgBuilt *osk_app_player_look_meshes(void) { return &C.built; }
int osk_app_chargen_available(void) { return C.ready; }

u32 app_chargen_revision(void) { return C.rev; }

float app_chargen_height(void) {
    int r = C.look.race ? osk_cg_race_find(C.look.race) : -1;
    return r >= 0 ? osk_cg_race((u32)r)->sex[C.look.female].height : 1.f;
}

int app_chargen_body(u64 *meshes, u32 *count, u32 cap, u32 covered) {
    if (!C.look.race || !C.built.count) return 0;
    for (u32 i = 0; i < C.built.count && *count < cap; i++) {
        if (C.built.body_part[i]) {
            u32 slot = C.built.biped[i];
            if (slot && (covered & slot)) continue;
        } else if ((covered & 0x2u) && i > 0) {
            continue; /* helmet: face only */
        }
        meshes[(*count)++] = C.built.key[i];
    }
    return 1;
}

void app_chargen_save(OskSaveWriter *w) {
    if (C.look.race) osk_save_put(w, OSK_CG_SAVE_CHUNK, 1, &C.look, sizeof C.look);
}

void app_chargen_load(const OskSaveImage *img) {
    u32 sz = 0;
    const void *p = osk_save_find(img, OSK_CG_SAVE_CHUNK, &sz, NULL);
    OskCgLook l;
    memset(&l, 0, sizeof l);
    if (p && sz >= sizeof l) memcpy(&l, p, sizeof l);
    if (!l.race && !C.look.race) return;
    if (l.race && !osk_cg_look_valid(&l)) OSK_LOGW("chargen: saved look race %08x not available", (unsigned)l.race);
    l.name[OSK_CG_NAME_LEN - 1] = 0;
    osk_app_set_player_look(&l);
}

/* Race menu requests (Settings > Character, New Game, the quest hook Game.ShowRaceMenu on T-QUEST's branch): the
 * platform app polls and opens the menu; it reports the close back. */
static struct { int pending, new_game, open; } RQ;

void osk_app_request_race_menu(int new_game) {
    if (!C.ready) return;
    RQ.pending = 1;
    RQ.new_game = new_game;
}

int osk_app_take_race_menu_request(int *new_game) {
    if (!RQ.pending) return 0;
    RQ.pending = 0;
    if (new_game) *new_game = RQ.new_game;
    RQ.open = 1;
    osk_app_refresh_body(); /* drops the helmet for the menu */
    return 1;
}

void osk_app_race_menu_closed(void) {
    RQ.open = 0;
    osk_app_refresh_body(); /* worn head gear back on */
    OSK_LOGI("chargen: race menu closed, look %s", C.look.race ? C.look.name : "(default)");
}

int osk_app_race_menu_open(void) { return RQ.open; }
