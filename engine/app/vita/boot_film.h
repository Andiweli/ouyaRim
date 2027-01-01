/* The film before the title. The original plays Data/Video/BGS_Logo.bik when it starts; here it is an mp4 made of the
 * player's own copy (README.md), ux0:data/opensk/intro.mp4. It runs while the game loads behind it. No file: no film. */
#ifndef OSK_APP_BOOT_FILM_H
#define OSK_APP_BOOT_FILM_H

#include <osk/types.h>

/* Before osk_gfx_init: the player takes its video memory first. Comes back when the first picture is on the screen, or
 * after BOOT_FILM_START_MS without one. Returns the video memory it holds (OskGfxConfig.boot_cdram_bytes), 0 = no film. */
u32 osk_boot_film_start(const char *path);
/* Until the film is over or a button is pressed; `now` = end it at once. */
void osk_boot_film_wait(int now);
/* Its memory goes back: once its last picture is off the screen (osk_gfx_boot_over). */
void osk_boot_film_free(void);

#endif
