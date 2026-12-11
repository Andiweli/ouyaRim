/* App glue for engine/chargen (T-CHARGEN), internal to engine/app: the player's look (race, sex, face, name) built
 * into meshes for engine/game/player_body, saved in the CHGN chunk, and the race-menu camera.
 * app.c calls: app_chargen_init (paks mounted), app_chargen_body (equipment: race skin + head parts instead of the
 * default Nord body / FaceGen head), app_chargen_revision (equipment refresh), app_chargen_save / _load. */
#ifndef OSK_APP_CHARGEN_H
#define OSK_APP_CHARGEN_H

#include "chargen/chargen.h"
#include "save/save.h"

/* Mounts <root>chargen.osk + chargen_tex.osk when present and loads the index. */
void app_chargen_init(const char *data_root);
void app_chargen_shutdown(void);
/* Appends the look's meshes to `meshes` (race skin for the biped slots not in `covered`: body 0x4, hands 0x8,
 * feet 0x80; tail always; head parts unless the hair slot 0x2 is covered, then the face only). Returns 0 when no
 * look is set (the caller keeps its defaults). */
int app_chargen_body(u64 *meshes, u32 *count, u32 cap, u32 covered);
void app_chargen_worn_begin(void);
u64 app_chargen_worn(const char *path, u64 key);
void app_chargen_worn_end(void);
u32 app_chargen_revision(void);
void app_chargen_save(OskSaveWriter *w);
void app_chargen_load(const OskSaveImage *img); /* absent chunk = no look (default body) */
/* Height scale of the look's race (1 without a look). */
float app_chargen_height(void);

#endif
