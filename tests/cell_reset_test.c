/* engine/inventory/cell_reset.c: places that are as new again, by their hours, by their zone's, and because a script says so (Cell.Reset). */
#include "inventory/inventory.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(x) ((x) ? (void)0 : (void)(fails++, printf("cell_reset_test.c:%d: %s\n", __LINE__, #x)))

enum { HOUSE = 0x100, YARD = 0x101, HALL = 0x200, CELLAR = 0x201, ZONE = 0x300 };

int main(void) {
    osk_cell_reset_forget();
    /* by its own hours, and only when something in it was changed */
    CHECK(!osk_cell_comes(HOUSE, 0, 240.f, 10.f));
    osk_cell_goes(HOUSE, 0, 1, 20.f);
    CHECK(!osk_cell_comes(HOUSE, 0, 240.f, 200.f));
    osk_cell_goes(HOUSE, 0, 1, 200.f);
    CHECK(osk_cell_comes(HOUSE, 0, 240.f, 441.f));
    osk_cell_goes(HOUSE, 0, 0, 442.f);
    CHECK(!osk_cell_comes(HOUSE, 0, 240.f, 2000.f));
    osk_cell_goes(HOUSE, 0, 0, 2000.f);

    /* a zone's cells: as long after the last of them was left */
    CHECK(!osk_cell_comes(HALL, ZONE, 240.f, 2000.f));
    osk_cell_goes(HALL, ZONE, 1, 2010.f);
    CHECK(!osk_cell_comes(CELLAR, ZONE, 240.f, 2010.f));
    osk_cell_goes(CELLAR, ZONE, 1, 2200.f);
    CHECK(!osk_cell_comes(HALL, ZONE, 240.f, 2300.f));
    osk_cell_goes(HALL, ZONE, 1, 2300.f);
    CHECK(osk_cell_comes(CELLAR, ZONE, 240.f, 2600.f) && osk_cell_comes(HALL, ZONE, 240.f, 2600.f));
    osk_cell_goes(CELLAR, ZONE, 0, 2601.f), osk_cell_goes(HALL, ZONE, 0, 2601.f);

    /* a script's word: the next time he comes, however soon, also where the hours say never; once */
    osk_cell_reset_due(YARD);
    CHECK(osk_cell_comes(YARD, 0, 0.f, 2602.f));
    osk_cell_goes(YARD, 0, 1, 2602.f);
    CHECK(!osk_cell_comes(YARD, 0, 0.f, 2603.f));
    /* ... said while he is in it: not lost when he goes, and kept in a save */
    osk_cell_reset_due(YARD);
    osk_cell_goes(YARD, 0, 1, 2604.f);
    u8 save[4096];
    const u32 n = osk_cell_reset_save(save, sizeof save);
    CHECK(n > 0);
    osk_cell_reset_forget();
    CHECK(osk_cell_reset_load(save, n) == OSK_OK);
    CHECK(osk_cell_comes(YARD, 0, 0.f, 2605.f));
    osk_cell_goes(YARD, 0, 0, 2605.f);
    CHECK(!osk_cell_comes(YARD, 0, 0.f, 2606.f));

    if (!fails) printf("cell reset: ok\n");
    return fails != 0;
}
