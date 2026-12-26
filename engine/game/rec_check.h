/* Makes a record table read whole into memory (osk/records.h) safe to use in place, whatever a damaged file holds. */
#ifndef OSK_GAME_REC_CHECK_H
#define OSK_GAME_REC_CHECK_H

#include <osk/records.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 0 = the table can't be used: its columns lie outside the payload, or its texts have no end. Else the rows are gone
 * through: a list that lies outside the table's lists is emptied, in the row (`payload` is written to), so nothing that
 * walks a list has to ask. A sound table is left as it is. */
int osk_rec_table_check(void *payload, u32 size);

#ifdef __cplusplus
}
#endif

#endif
