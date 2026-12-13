/* OSKR table rows (Agent G1): header + sorted key column resident, rows / list entries / strings copied out on request.
 * Used by the combat glue (NPC_, RACE, WEAP, ARMO, GMST, ATTA, STRP) and the item db (I1).
 * T-P3 resident tables: on-demand reads were synchronous pak reads on the game thread (~3.3 ms per random request on
 * the HARDWARE memory card; HARDWARE run 2 hitches lined up with them), so osk_rec_lookup_open now keeps
 *   - the whole payload in RAM when it is <= OSK_REC_RESIDENT_FULL_KB (512 KB: every item/combat table but NPC_/STRP),
 *   - the row block only for keyed tables whose rows are <= OSK_REC_RESIDENT_ROWS_KB (1280 KB: NPC_ rows, 1.1 MB),
 * shared between lookups of the same pak entry (refcounted; open/close on the game thread only). Lists and strings
 * outside the resident range (NPC_ lists, STRP names) are still read from the pak. Total for the slice: ~2.4 MB,
 * read once at init (one sequential read per table). */
#ifndef OSK_GAME_REC_LOOKUP_H
#define OSK_GAME_REC_LOOKUP_H

#include <osk/records.h>

typedef struct OskRecLookup {
    OskRecTableHeader hdr;
    u32 *keys;          /* malloc'd key column */
    const void *pak;    /* OskPak */
    const void *entry;  /* OskPakEntry */
    int ok;
    const u8 *res;      /* T-P3: resident bytes [res_off, res_off + res_size) of the payload (NULL = none) */
    u32 res_off, res_size;
    int keys_shared;    /* keys point into the resident payload (not malloc'd) */
} OskRecLookup;

#define OSK_REC_RESIDENT_FULL_KB 1536u
#define OSK_REC_RESIDENT_ROWS_KB 1536u
/* Bytes held by resident tables (all lookups, shared copies counted once). */
u32 osk_rec_lookup_resident_bytes(void);

/* fourcc of a table in the mounted paks (last mounted wins via osk_assets_find). Returns 1 when found. */
int osk_rec_lookup_open(OskRecLookup *t, u32 fourcc);
void osk_rec_lookup_close(OskRecLookup *t);
/* Copies the row for `key` into out (row_size bytes, at most cap). Returns 1 when found. */
int osk_rec_lookup_row(const OskRecLookup *t, u32 key, void *out, u32 cap);
/* Row by index (0..count-1). */
int osk_rec_lookup_row_at(const OskRecLookup *t, u32 index, void *out, u32 cap);
/* Copies list entries (entry_u32s words each) of `l` into out (at most cap_entries). Returns entries copied. */
u32 osk_rec_lookup_list(const OskRecLookup *t, OskRecList l, u32 entry_u32s, u32 *out, u32 cap_entries);
/* T-P4: payload byte range [*off, *off + *bytes) of list l (at most cap_entries). Returns 1 when it is resident
 * (osk_rec_lookup_list copies it without a pak read), 0 when osk_rec_lookup_list would read the pak (game-thread
 * callers stream the range instead: t->pak / t->entry, osk_stream_request_entry), -1 for an empty / bad list. */
int osk_rec_lookup_list_range(const OskRecLookup *t, OskRecList l, u32 entry_u32s, u32 cap_entries, u32 *off, u32 *bytes);
/* NUL-terminated string at `off` of a string pool table ('STRP'): copies up to cap-1 bytes. */
int osk_rec_lookup_str(const OskRecLookup *pool, u32 off, char *out, u32 cap);

#endif
