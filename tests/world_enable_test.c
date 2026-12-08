/* Q3: world enable masks with the three-state external ref state (quest system: default / enabled by script /
 * disabled by script) on a synthetic cell. Exercises engine/world/world_enable.c directly (no streaming, no GPU). */
#include <math.h>
#include <string.h>

#include "core_check.h"
#include "world/world_landscape.h"

enum { R_PERS_OFF = 0x101, R_PERS_ON = 0x102, R_CHILD = 0x103, R_PLAIN = 0x104, R_PLAIN_OFF = 0x105 };

static struct { u32 form; int state; } g_state[8];
static int state_fn(void *user, u32 form) {
    (void)user;
    for (int i = 0; i < 8; i++)
        if (g_state[i].form == form) return g_state[i].state;
    return -1;
}
static void set_state(u32 form, int s) {
    for (int i = 0; i < 8; i++)
        if (g_state[i].form == form || !g_state[i].form) { g_state[i].form = form; g_state[i].state = s; return; }
}

static int hidden(u32 cell_id, u32 ri) {
    const u8 *m = we_mask(cell_id);
    return m ? m[ri] : 0;
}

int main(void) {
    static union { OskCellHeader h; u8 b[4096]; } buf;
    memset(&buf, 0, sizeof buf);
    OskCellEnableParent *ep = (OskCellEnableParent *)(buf.b + 512);
    ep[0].ref_index = 2;
    ep[0].parent_form_id = R_PERS_ON;
    ep[0].flags = OSK_ENABLE_PARENT_OPPOSITE;
    ep[0].parent_ref_index = 1;
    buf.h.enable_parent_count = 1;
    buf.h.enable_parent_offset = 512;
    OskCellRef refs[5];
    memset(refs, 0, sizeof refs);
    const u32 forms[5] = {R_PERS_OFF, R_PERS_ON, R_CHILD, R_PLAIN, R_PLAIN_OFF};
    const u16 flags[5] = {OSK_REFF_PERSISTENT | OSK_REFF_DISABLED, OSK_REFF_PERSISTENT, OSK_REFF_ENABLE_PARENT, 0,
                          OSK_REFF_DISABLED};
    for (int i = 0; i < 5; i++) {
        refs[i].form_id = forms[i];
        refs[i].flags = flags[i];
        refs[i].sphere[3] = 50.f;
    }
    OskWorldCell cell;
    memset(&cell, 0, sizeof cell);
    cell.id = 1;
    cell.form_id = 0xC0;
    cell.hdr = &buf.h;
    cell.refs = refs;
    cell.ref_count = 5;

    CHECK(we_init(8) == OSK_OK);
    /* no state source: only enable-parent children are candidates; child = opposite of an enabled parent -> hidden */
    CHECK(!we_has_state_fn());
    we_cell_event(1, &cell, 1, sizeof buf);
    u32 frame = 1;
    we_update(frame);
    CHECK(!hidden(1, 0) && !hidden(1, 1) && hidden(1, 2) && !hidden(1, 3) && we_hidden_count() == 1);

    /* state source answering "default" for everything: persistent refs keep their initial state */
    osk_world_set_ref_state_fn(state_fn, NULL);
    CHECK(we_has_state_fn());
    we_cell_event(1, &cell, 1, sizeof buf); /* candidates are counted when the cell becomes ready */
    we_update(++frame);
    CHECK(hidden(1, 0) && !hidden(1, 1) && hidden(1, 2) && we_hidden_count() == 2);

    /* scripts: Enable() the initially disabled persistent ref, Disable() the parent -> the opposite child appears */
    set_state(R_PERS_OFF, 0);
    set_state(R_PERS_ON, 1);
    frame += 30; /* re-evaluated every 30 updates while a state source is installed */
    we_update(frame);
    CHECK(!hidden(1, 0) && hidden(1, 1) && !hidden(1, 2) && we_hidden_count() == 1);

    /* an explicit state on the child wins over its parent */
    set_state(R_CHILD, 1);
    frame += 30;
    we_update(frame);
    CHECK(hidden(1, 2));
    set_state(R_CHILD, 0);
    set_state(R_PERS_ON, 0);
    frame += 30;
    we_update(frame);
    CHECK(!hidden(1, 1) && !hidden(1, 2)); /* explicitly enabled although its enabled parent says "opposite" */

    /* non-persistent refs without an enable parent are not candidates (never masked) */
    set_state(R_PLAIN, 1);
    frame += 30;
    we_update(frame);
    CHECK(!hidden(1, 3) && !hidden(1, 4));

    osk_world_set_ref_state_fn(NULL, NULL);
    we_cell_event(1, &cell, 0, 0);
    we_shutdown();
    printf("world enable tests ok\n");
    return 0;
}
