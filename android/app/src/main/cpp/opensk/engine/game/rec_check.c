/* See rec_check.h. */
#include "game/rec_check.h"

#include <osk/actors.h>
#include <osk/packages.h>
#include <osk/records_ai.h>
#include <osk/records_dialogue.h>
#include <osk/records_ext.h>
#include <osk/records_magic.h>
#include <osk/records_quest.h>

#include <stddef.h>
#include <string.h>

#include "core/log.h"

/* The lists of a row: where the OskRecList is, u32 per entry. The tables the quest, dialogue and actor code reads in place;
 * game/rec_lookup.c checks each list when it is asked for one. */
typedef struct { char tag[5]; u16 at; u8 words; } RowList;
#define L(tag, type, field, words) {tag, (u16)offsetof(type, field), words}
#define ONE(tag, words) {tag, 0, words}
static const RowList kLists[] = {
    L("QUST", OskRecQust, stages, 4), L("QUST", OskRecQust, logs, 4), L("QUST", OskRecQust, objectives, 8), L("QUST", OskRecQust, targets, 2),
    L("QUST", OskRecQust, aliases, 16), L("QUST", OskRecQust, globals, 1),
    L("REFL", OskRecRefLoc, linked, 2), L("LCTN", OskRecLctn, keywords, 1), L("LCTN", OskRecLctn, refs, 2), L("LCTN", OskRecLctn, uniques, 2),
    L("XAPR", OskRecXapr, children, 3),
    L("NPC_", OskRecNpc, factions, 2), L("NPC_", OskRecNpc, packages, 1), L("NPC_", OskRecNpc, inventory, 2), L("NPC_", OskRecNpc, spells, 1),
    L("NPC_", OskRecNpc, keywords, 1), L("NPC_", OskRecNpc, head_parts, 1), L("NPC_", OskRecNpc, perks, 2),
    L("LVLN", OskRecLvl, entries, 3), L("FACT", OskRecFact, relations, 3), L("RACE", OskRecRace, keywords, 1), L("RACE", OskRecRace, spells, 1),
    L("ARMO", OskRecArmo, addons, 1), L("ARMO", OskRecArmo, item.keywords, 1),
    L("QCND", OskRecQcnd, aliases, 8), L("QCND", OskRecQcnd, logs, 4), L("QCND", OskRecQcnd, targets, 4), L("DIAL", OskRecDial, infos, 1),
    L("INFO", OskRecInfo, responses, 4), L("INFO", OskRecInfo, choices, 1), L("SCEN", OskRecScen, actors, 2), L("SCEN", OskRecScen, phases, 6),
    L("SCEN", OskRecScen, actions, 8), L("SCAX", OskRecScax, actions, 4), L("SMND", OskRecSmnd, quests, 1), L("FLST", OskRecFlst, forms, 1),
    L("SPEL", OskRecSpel, effects, 4), L("SPEL", OskRecSpel, keywords, 1), L("ENCH", OskRecEnch, effects, 4), L("MGEF", OskRecMgef, keywords, 1), L("EFCD", OskRecEfcd, conds, 9),
    L("IMAD", OskRecImad, keys, 6),
    L("PKAI", OskRecPkai, leaves, 5), L("PKAI", OskRecPkai, inputs, 4), L("AREF", OskRecAiRef, linked, 2), L("RGNP", OskRecRegionMap, points, 2),
    ONE("RGNR", 1), ONE("QAPK", 2), ONE("SCAP", 2), ONE("NPKG", 1), ONE("RAKW", 1), ONE("QAFC", 2), ONE("QAFI", 2), ONE("DXAP", 3),
    L("NPCA", OskRecNpcLook, meshes, 4), L("BODY", OskRecNpcLook, meshes, 4), L("PACK", OskRecPackage, conditions, 4),
    L("ASCH", OskRecActorSched, entries, 8), ONE("ATTA", 4), ONE("AOBJ", 6), ONE("ACTC", 1),
};

int osk_rec_table_check(void *payload, u32 size) {
    OskRecTableHeader *h = (OskRecTableHeader *)payload;
    if (!payload || !osk_rec_table_sound(h, size)) return 0;
    if (osk_rec_is_pool(h) && h->count && ((const char *)payload)[h->rows_offset + h->count - 1u]) return 0;
    char tag[5] = {0};
    memcpy(tag, (const u8 *)h + offsetof(OskRecTableHeader, rec_type), 4);
    u32 emptied = 0;
    for (u32 k = 0; k < OSK_ARRAY_COUNT(kLists); k++) {
        if (memcmp(kLists[k].tag, tag, 4) || (u32)kLists[k].at + sizeof(OskRecList) > h->row_size) continue;
        u8 *at = (u8 *)payload + h->rows_offset + kLists[k].at;
        for (u32 i = 0; i < h->count; i++, at += h->row_size) {
            OskRecList *l = (OskRecList *)(void *)at;
            if (!l->count || osk_rec_list_sound(payload, *l, kLists[k].words)) continue;
            l->first = l->count = 0;
            emptied++;
        }
    }
    if (emptied) OSK_LOGE("records: %s is damaged: %u lists left out", tag, (unsigned)emptied);
    return 1;
}
