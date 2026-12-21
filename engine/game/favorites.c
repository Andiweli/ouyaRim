#include "game/favorites.h"

#include <string.h>

static u32 s_form[OSK_FAVORITES_MAX], s_n;

static u32 find(u32 form) {
    u32 i = 0;
    while (i < s_n && s_form[i] != form) i++;
    return i;
}
int osk_favorite(u32 form) { return find(form) < s_n; }
void osk_favorite_toggle(u32 form) {
    const u32 i = find(form);
    if (i < s_n) s_form[i] = s_form[--s_n];
    else if (form && s_n < OSK_FAVORITES_MAX) s_form[s_n++] = form;
}
u32 osk_favorites(const u32 **forms) {
    *forms = s_form;
    return s_n;
}
u32 osk_favorites_save(void *dst, u32 cap) {
    if (cap < sizeof s_form) return 0;
    memcpy(dst, s_form, s_n * 4);
    return s_n * 4;
}
void osk_favorites_load(const void *src, u32 size) {
    s_n = 0;
    for (u32 i = 0; src && i + 4 <= size && s_n < OSK_FAVORITES_MAX; i += 4) {
        u32 form;
        memcpy(&form, (const u8 *)src + i, 4);
        if (form && !osk_favorite(form)) s_form[s_n++] = form; /* a form twice would stay a favourite when taken off */
    }
}
