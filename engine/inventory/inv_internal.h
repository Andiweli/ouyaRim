/* engine/inventory internals shared by its .c files. Agent I1. */
#ifndef OSK_INV_INTERNAL_H
#define OSK_INV_INTERNAL_H

#include <osk/hash.h>
#include <osk/records.h>
#include <osk/records_magic.h>
#include <osk/types.h>

#include "game/rec_lookup.h"

enum { INV_TAB_CONT = 1, INV_TAB_LVLI, INV_TAB_OTFT, INV_TAB_NPC, INV_TAB_ENCH, INV_TAB_MGEF, INV_TAB_SLGM, INV_TAB_GLOB };

const OskRecLookup *inv_tab(int which);
int inv_is_lvli(u32 form);
int inv_read_ench(u32 ench_form, OskRecEnch *out, OskItemEffect *fx, u32 max_fx, u32 *fx_count);
int inv_read_mgef(u32 mgef_form, OskRecMgef *out);
int inv_read_slgm(u32 form, OskRecSlgm *out);
int inv_read_glob(u32 form, f32 *out);
static inline u64 inv_path_key(const char *p) { return osk_path_key(p); }

/* xorshift32 */
static inline u32 inv_rand(u32 *s) {
    u32 x = *s ? *s : 0x9E3779B9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *s = x;
    return x;
}

/* save blob helpers */
#define INV_PUT(p, v) do { memcpy((p), &(v), sizeof(v)); (p) += sizeof(v); } while (0)
#define INV_GET(p, v) do { memcpy(&(v), (p), sizeof(v)); (p) += sizeof(v); } while (0)

void inv_made_info(const OskMadeItem *m, OskItemInfo *o); /* o: the base's */
void inv_loot_reset(void);
void inv_player_mark_dirty(void);

#endif
