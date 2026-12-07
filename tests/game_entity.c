#include "game_test.h"

int main(void) {
    OskEntityStore s;
    size_t n = osk_entity_store_size(256);
    void *mem = malloc(n);
    CHECK(osk_entity_store_init(&s, mem, n - 1, 256) == OSK_ERR_NOMEM);
    CHECK(osk_entity_store_init(&s, mem, n, 256) == OSK_OK);

    OskEntityDesc d;
    memset(&d, 0, sizeof(d));
    d.form_id = 0x13985;
    d.base_form_id = 7;
    d.cell = 3;
    d.transform.pos[0] = 10;
    OskEntity a = osk_entity_create(&s, &d);
    CHECK(a != 0);
    CHECK(osk_entity_find_form(&s, 0x13985) == a);
    CHECK(osk_entity_create(&s, &d) == 0); /* duplicate form id */
    u32 slot = osk_entity_slot(&s, a);
    CHECK(slot != OSK_ENTITY_NO_SLOT);
    CHECK(s.world[slot * 12 + 3] == 10 && s.world[slot * 12 + 0] == 1);

    osk_entity_destroy(&s, a);
    CHECK(!osk_entity_alive(&s, a));
    CHECK(osk_entity_find_form(&s, 0x13985) == 0);
    osk_entity_destroy(&s, a); /* stale handle is ignored */
    CHECK(s.count == 0);

    /* cycle every slot until the first one is reused: same slot, new generation */
    OskEntity again = 0;
    d.form_id = 0;
    for (int i = 0; i < 256; i++) {
        OskEntity e = osk_entity_create(&s, &d);
        CHECK(e != 0 && e != a);
        if (osk_entity_slot_of(e) == slot) again = e;
    }
    CHECK(again != 0 && osk_entity_gen_of(again) == osk_entity_gen_of(a) + 1);
    CHECK(!osk_entity_alive(&s, a) && osk_entity_alive(&s, again));
    CHECK(osk_entity_create(&s, &d) == 0); /* full */
    CHECK(osk_entity_destroy_cell(&s, 3) == 256);
    CHECK(s.count == 0);

    /* generation wraps past 4095 without ever producing handle 0 */
    OskEntityStore one;
    size_t n1 = osk_entity_store_size(1);
    CHECK(osk_entity_store_init(&one, malloc(n1), n1, 1) == OSK_OK);
    for (int i = 0; i < 9000; i++) {
        OskEntity e = osk_entity_create(&one, &d);
        CHECK(e != 0 && osk_entity_gen_of(e) != 0);
        osk_entity_destroy(&one, e);
    }

    /* active set is separate and survives removal from the middle */
    OskEntity h[100];
    for (u32 i = 0; i < 100; i++) {
        d.form_id = 1000 + i;
        d.cell = i & 1;
        h[i] = osk_entity_create(&s, &d);
        if (i % 3 == 0) osk_entity_set_active(&s, h[i], 1);
    }
    u32 count;
    osk_entity_active_slots(&s, &count);
    CHECK(count == 34);
    osk_entity_set_active(&s, h[0], 1); /* idempotent */
    osk_entity_set_active(&s, h[3], 0);
    osk_entity_destroy(&s, h[6]);
    const u32 *act = osk_entity_active_slots(&s, &count);
    CHECK(count == 32);
    for (u32 i = 0; i < count; i++) CHECK(s.flags[act[i]] & OSK_ENTF_ACTIVE);

    /* form map stays consistent under heavy deletion (backward-shift) */
    CHECK(osk_entity_destroy_cell(&s, 1) == 50);
    for (u32 i = 0; i < 100; i++) {
        OskEntity found = osk_entity_find_form(&s, 1000 + i);
        if ((i & 1) || i == 6) CHECK(found == 0);
        else CHECK(found == h[i]);
    }
    TEST_REPORT();
}
