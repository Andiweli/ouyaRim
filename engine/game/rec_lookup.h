/* On-demand OSKR table rows (Agent G1): keeps only a table's header + sorted key column resident and reads single
 * rows / list entries from the pak when asked (synchronous small reads; for load time and rare gameplay events such as
 * the first hit on an NPC). Used for NPC_, RACE, WEAP, ARMO, GMST and ATTA lookups by the combat glue. */
#ifndef OSK_GAME_REC_LOOKUP_H
#define OSK_GAME_REC_LOOKUP_H

#include <osk/records.h>

typedef struct OskRecLookup {
    OskRecTableHeader hdr;
    u32 *keys;          /* malloc'd key column */
    const void *pak;    /* OskPak */
    const void *entry;  /* OskPakEntry */
    int ok;
} OskRecLookup;

/* fourcc of a table in the mounted paks (last mounted wins via osk_assets_find). Returns 1 when found. */
int osk_rec_lookup_open(OskRecLookup *t, u32 fourcc);
void osk_rec_lookup_close(OskRecLookup *t);
/* Copies the row for `key` into out (row_size bytes, at most cap). Returns 1 when found. */
int osk_rec_lookup_row(const OskRecLookup *t, u32 key, void *out, u32 cap);
/* Row by index (0..count-1). */
int osk_rec_lookup_row_at(const OskRecLookup *t, u32 index, void *out, u32 cap);
/* Copies list entries (entry_u32s words each) of `l` into out (at most cap_entries). Returns entries copied. */
u32 osk_rec_lookup_list(const OskRecLookup *t, OskRecList l, u32 entry_u32s, u32 *out, u32 cap_entries);
/* NUL-terminated string at `off` of a string pool table ('STRP'): copies up to cap-1 bytes. */
int osk_rec_lookup_str(const OskRecLookup *pool, u32 off, char *out, u32 cap);

#endif
