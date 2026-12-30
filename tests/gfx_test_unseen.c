/* Host test: what stands behind something is left out by the chip's own word (engine/gfx/gfx_unseen.h). The answers come three
 * frames late, as on the Vita. */
#include <stdio.h>
#include <string.h>

#include "gfx/gfx_unseen.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

#define STRIDE (OSK_UNSEEN_SLOTS * OSK_UNSEEN_IDS)
static u32 count[OSK_UNSEEN_CORES * STRIDE];
static OskUnseen u;
static u32 frame = 1;
static int answers = 1;

/* One frame of things [0, n): in_sight says which have pixels, show gets how much of each was drawn. */
static void step(u32 n, const u8 *in_sight, u32 *show, int fresh, const char *key) {
    if (frame > 3u) osk_unseen_answer(&u, frame - 3u, count + ((frame - 3u) % OSK_UNSEEN_SLOTS) * OSK_UNSEEN_IDS, STRIDE);
    osk_unseen_begin(&u, frame);
    const u32 s = (frame % OSK_UNSEEN_SLOTS) * OSK_UNSEEN_IDS;
    for (u32 c = 0; c < OSK_UNSEEN_CORES; c++) memset(count + c * STRIDE + s, 0, OSK_UNSEEN_IDS * sizeof(u32));
    if (answers) count[2u * STRIDE + s + OSK_UNSEEN_SURE] = 1;
    for (u32 i = 0; i < n; i++) {
        show[i] = osk_unseen_ask(&u, i, key + i, frame, fresh);
        if (show[i] && in_sight[i] && answers) count[(i % OSK_UNSEEN_CORES) * STRIDE + s + i] = 1; /* (on one of the cores) */
    }
    frame++;
}

int main(void) {
    enum { N = 200 };
    static u8 seen[N];
    static u32 show[N], was[N];
    static const char key[N + 1] = "";
    for (u32 i = 0; i < N; i++) seen[i] = i % 5u == 0;

    for (u32 f = 0; f < 4; f++) { /* all of them until the answers are there */
        step(N, seen, show, 0, key);
        for (u32 i = 0; i < N; i++) CHECK(show[i] == OSK_UNSEEN_FULL);
    }
    u32 drawn = 0;
    for (u32 f = 0; f < 64; f++) {
        step(N, seen, show, 0, key);
        for (u32 i = 0; i < N; i++) {
            if (seen[i]) CHECK(show[i] == OSK_UNSEEN_FULL); /* what is in sight never changes */
            else CHECK(f < 2 || show[i] <= 1u);             /* the question itself is all but transparent */
            if (f >= 32) drawn += show[i] != 0;
        }
    }
    CHECK(drawn == 32u * (N / 5u + (N - N / 5u) / OSK_UNSEEN_REST)); /* (in the long run) */

    memset(seen, 1, sizeof seen); /* they come out from behind it: soon, and never at once */
    memcpy(was, show, sizeof was);
    u32 late = 0;
    for (u32 f = 0; f < 32; f++) {
        memcpy(was, show, sizeof was);
        step(N, seen, show, 0, key);
        for (u32 i = 0; i < N; i++) {
            CHECK(show[i] <= was[i] + 1u);
            if (show[i] < OSK_UNSEEN_FULL) late = f;
        }
    }
    CHECK(late < OSK_UNSEEN_REST + 3u + OSK_UNSEEN_FULL);

    memset(seen, 0, sizeof seen);
    for (u32 f = 0; f < 20; f++) step(N, seen, show, 0, key);
    CHECK(show[0] <= 1u);
    step(N, seen, show, 1, key); /* a turn of the view: whole, at once */
    CHECK(show[0] == OSK_UNSEEN_FULL && show[N - 1] == OSK_UNSEEN_FULL);
    for (u32 f = 0; f < 20; f++) step(N, seen, show, 0, key);
    CHECK(show[0] <= 1u);
    for (u32 f = 0; f < 12; f++) step(0, seen, show, 0, key); /* away for a while */
    step(N, seen, show, 0, key);
    CHECK(show[0] == OSK_UNSEEN_FULL);
    for (u32 f = 0; f < 20; f++) step(N, seen, show, 0, key);
    CHECK(show[0] <= 1u);
    static const char other[N + 1] = "";
    step(N, seen, show, 0, other); /* another world: other things under these numbers */
    CHECK(show[0] == OSK_UNSEEN_FULL);

    for (u32 f = 0; f < 20; f++) step(N, seen, show, 0, other);
    CHECK(show[0] <= 1u);
    answers = 0; /* a chip that does not count: everything is drawn */
    for (u32 f = 0; f < 4; f++) step(N, seen, show, 0, other);
    for (u32 f = 0; f < 20; f++) {
        step(N, seen, show, 0, other);
        for (u32 i = 0; i < N; i++) CHECK(show[i] == OSK_UNSEEN_FULL);
    }
    CHECK(osk_unseen_ask(&u, OSK_UNSEEN_IDS + 5u, key, frame, 0) == OSK_UNSEEN_FULL); /* more than there are numbers */
    printf("gfx_unseen: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
