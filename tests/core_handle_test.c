#include "core_check.h"
#include "core/handle.h"

int main(void)
{
    static u8 mem[64 * 8];
    OskHandlePool p;
    CHECK(osk_handle_pool_mem_size(64) <= sizeof mem);
    CHECK(osk_handle_pool_init(&p, mem, 0) != OSK_OK);
    CHECK(osk_handle_pool_init(&p, mem, OSK_HANDLE_MAX_CAPACITY + 1) != OSK_OK);
    CHECK(osk_handle_pool_init(&p, mem, 64) == OSK_OK);
    CHECK(!osk_handle_valid(&p, 0));

    OskHandle h[64];
    for (u32 i = 0; i < 64; i++) {
        h[i] = osk_handle_alloc(&p);
        CHECK(h[i] && osk_handle_index(h[i]) == i && osk_handle_valid(&p, h[i]));
        CHECK(osk_handle_at(&p, i) == h[i]);
    }
    CHECK(osk_handle_alloc(&p) == 0 && p.live == 64);

    /* stale handles stay invalid after the slot is reused */
    OskHandle old = h[10];
    CHECK(osk_handle_free(&p, old));
    CHECK(!osk_handle_free(&p, old) && !osk_handle_valid(&p, old));
    CHECK(osk_handle_at(&p, 10) == 0);
    OskHandle fresh = osk_handle_alloc(&p);
    CHECK(osk_handle_index(fresh) == 10 && fresh != old);
    CHECK(osk_handle_gen(fresh) == osk_handle_gen(old) + 1);
    CHECK(!osk_handle_valid(&p, old) && osk_handle_valid(&p, fresh));
    CHECK(!osk_handle_valid(&p, 0x000FFFFF)); /* index out of range */

    /* FIFO recycling */
    CHECK(osk_handle_free(&p, h[3]));
    CHECK(osk_handle_free(&p, h[7]));
    CHECK(osk_handle_free(&p, h[1]));
    CHECK(osk_handle_index(osk_handle_alloc(&p)) == 3);
    CHECK(osk_handle_index(osk_handle_alloc(&p)) == 7);
    CHECK(osk_handle_index(osk_handle_alloc(&p)) == 1);
    CHECK(osk_handle_alloc(&p) == 0);

    /* generation wraps 4095 -> 1, never 0, so a handle is never 0 */
    CHECK(osk_handle_pool_init(&p, mem, 1) == OSK_OK);
    OskHandle first = osk_handle_alloc(&p), cur = first;
    for (u32 i = 0; i < 4094; i++) {
        CHECK(osk_handle_free(&p, cur));
        cur = osk_handle_alloc(&p);
        CHECK(cur != 0 && cur != first && osk_handle_gen(cur) != 0);
    }
    CHECK(osk_handle_gen(cur) == 4095);
    CHECK(osk_handle_free(&p, cur));
    CHECK(osk_handle_alloc(&p) == first);

    /* random churn against a model */
    static u32 big_mem[512 * 2];
    CHECK(osk_handle_pool_init(&p, big_mem, 512) == OSK_OK);
    static OskHandle live[512];
    u32 count = 0;
    for (u32 i = 0; i < 100000; i++) {
        if (count && (rnd() & 1)) {
            u32 k = rnd_below(count);
            OskHandle dead = live[k];
            CHECK(osk_handle_free(&p, dead));
            CHECK(!osk_handle_valid(&p, dead));
            live[k] = live[--count];
        } else {
            OskHandle n = osk_handle_alloc(&p);
            if (count == 512)
                CHECK(n == 0);
            else {
                CHECK(n && osk_handle_valid(&p, n));
                live[count++] = n;
            }
        }
        CHECK(p.live == count);
    }
    for (u32 i = 0; i < count; i++)
        CHECK(osk_handle_valid(&p, live[i]));
    puts("core_handle: OK");
    return 0;
}
