/* What the player marked as favourite: items, spells, shouts and powers (form ids). */
#ifndef OSK_GAME_FAVORITES_H
#define OSK_GAME_FAVORITES_H

#include <osk/types.h>

#define OSK_FAVORITES_MAX 128

int osk_favorite(u32 form);          /* 1 = it is one */
void osk_favorite_toggle(u32 form);
u32 osk_favorites(const u32 **forms); /* count */
/* The two quick keys of the favorites menu: the form on each, 0 = none. A form is on one of them at most. */
u32 osk_favorite_key(int which);
void osk_favorite_key_set(int which, u32 form); /* the same form on the same key again takes it off */
u32 osk_favorites_save(void *dst, u32 cap); /* bytes */
void osk_favorites_load(const void *src, u32 size); /* NULL = none */

#endif
