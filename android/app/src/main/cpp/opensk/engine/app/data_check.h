/* Are the converted files on the card the ones this version of the game reads? The converter writes into opensk_manifest.txt which
 * format each part has and how long each file is; the installer copies it last. A new game on old files runs, but what the
 * new files brought is missing without a word (pillars that do not turn, levers that do not move). */
#ifndef OSK_APP_DATA_CHECK_H
#define OSK_APP_DATA_CHECK_H

#include "core/log.h"

typedef struct OskDataFormat { const char *stage; int format, since; } OskDataFormat; /* since: files from that format on still do (0: only this one) */
extern const OskDataFormat osk_data_formats[]; /* scripts/convert_all.py STAGE_FORMAT, ends with a NULL (installer_copy_test compares) */

/* root: the folder of the files, with its slash. 1 = all there; 0 = not, and msg says what to do. */
#define OSK_DATA_OLD "The game files on this OUYA were made for an older version of the game." /* msg starts so when all are there, only older */
int osk_data_check(const char *root, char *msg, u32 cap);

#endif
