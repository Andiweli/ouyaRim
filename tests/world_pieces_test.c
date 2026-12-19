/* Issue #16, set pieces (engine/world/pieces.c; the Helgen keep's hallway that falls in): what is drawn before, during and
 * after, where each piece is on its way, and that the rubble is there once it is over. Synthetic 'DPCE' rows. */
#include "world/pieces.h"

#include <math.h>
#include <string.h>

#include "core_check.h"

enum { N = OSK_WORLD_DOOR_PARTS + 2, KEYS = 3, BEFORE = 0x100, DURING, AFTER, STONE };

static u32 s_data[N * 8 + N * KEYS * 4];

static OskRecPieces scene(void) {
    OskRecPieces s = {.count = N, .keys = KEYS, .col_t = 0.5f, .before = {BEFORE, 7}, .during = {DURING, 7}, .after = {AFTER, 7}};
    const f32 sphere[4] = {0.f, 0.f, 100.f, 300.f};
    memcpy(s.before_sphere, sphere, 16), memcpy(s.during_sphere, sphere, 16), memcpy(s.after_sphere, sphere, 16);
    OskRecPiece *q = (OskRecPiece *)s_data;
    s16 *k = (s16 *)(s_data + N * 8u);
    for (u32 p = 0; p < N; p++, k += KEYS * 8) {
        q[p] = (OskRecPiece){{STONE + p, 7}, {(f32)(10 * p), 0.f, 200.f, 5.f}, 0.f, 1.f};
        /* falls 200 units, all of it in the second half, and lands turned a quarter about z */
        const f32 at[KEYS][5] = {{(f32)(10 * p), 0.f, 200.f, 0.f, 1.f}, {(f32)(10 * p), 0.f, 200.f, 0.f, 1.f}, {(f32)(10 * p), 30.f, 0.f, 0.70710678f, 0.70710678f}};
        for (u32 i = 0; i < KEYS; i++) {
            for (int a = 0; a < 3; a++) k[i * 8 + a] = (s16)lrintf(at[i][a] * 16.f);
            k[i * 8 + 3] = k[i * 8 + 4] = k[i * 8 + 5] = 0;
            k[i * 8 + 6] = (s16)lrintf(at[i][3] * 32767.f), k[i * 8 + 7] = (s16)lrintf(at[i][4] * 32767.f);
        }
    }
    q[1].on = 0.75f; /* seen late */
    return s;
}
static void apply(const f32 m[12], f32 x, f32 y, f32 z, f32 o[3]) {
    for (int i = 0; i < 3; i++) o[i] = m[i * 4] * x + m[i * 4 + 1] * y + m[i * 4 + 2] * z + m[i * 4 + 3];
}
static int near3(const f32 *a, f32 x, f32 y, f32 z) { return fabsf(a[0] - x) < 0.1f && fabsf(a[1] - y) < 0.1f && fabsf(a[2] - z) < 0.1f; }
static u32 has(const OskWorldDoor *d, u32 n, u32 mesh) { /* 0 no, 1 kept in memory only, 2 drawn */
    for (u32 i = 0; i < n; i++)
        for (u32 p = 0; p < d[i].parts; p++)
            if ((u32)d[i].part[p].mesh == mesh) return d[i].hold || d[i].part[p].sphere[3] < 0.f ? 1 : 2;
    return 0;
}

int main(void) {
    const OskRecPieces s = scene();
    f32 m[12], o[3];
    osk_piece_at(&s, s_data, 2, 0.f, m);
    apply(m, 25.f, 0.f, 200.f, o);
    CHECK(near3(o, 25.f, 0.f, 200.f)); /* not begun: as the model has it */
    osk_piece_at(&s, s_data, 2, 0.5f, m);
    apply(m, 25.f, 0.f, 200.f, o);
    CHECK(near3(o, 25.f, 0.f, 200.f));
    osk_piece_at(&s, s_data, 2, 0.75f, m); /* half way down, an eighth round */
    apply(m, 20.f, 0.f, 200.f, o);
    CHECK(near3(o, 20.f, 15.f, 100.f));
    osk_piece_at(&s, s_data, 2, 1.f, m);
    apply(m, 25.f, 0.f, 200.f, o);
    CHECK(near3(o, 20.f, 35.f, 0.f)); /* on the floor, turned about its own middle */
    f32 past[12];
    osk_piece_at(&s, s_data, 2, 7.f, past);
    CHECK(!memcmp(m, past, sizeof m)); /* it stays there */

    const f32 world[12] = {1.f, 0.f, 0.f, 1000.f, 0.f, 1.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f};
    OskWorldDoor d[8];
    /* standing, the player far off: the hallway as it was, nothing else in memory */
    u32 n = osk_pieces_draw(&s, s_data, 0.f, 0, 0x11, 0x22, world, 1.f, d, 8);
    CHECK(n == 1 && has(d, n, BEFORE) == 2 && !has(d, n, AFTER) && !has(d, n, STONE));
    CHECK(d[0].form_id == 0x11 && d[0].base_form_id == 0x22 && d[0].part[0].sphere[0] == 1000.f);
    /* standing, near: what the fall needs is loaded, not drawn */
    n = osk_pieces_draw(&s, s_data, 0.f, 1, 0x11, 0x22, world, 1.f, d, 8);
    CHECK(n == 5 && has(d, n, BEFORE) == 2 && has(d, n, AFTER) == 1 && has(d, n, DURING) == 1);
    for (u32 p = 0; p < N; p++) CHECK(has(d, n, STONE + p) == 1);
    /* falling */
    n = osk_pieces_draw(&s, s_data, 0.5f, 1, 0x11, 0x22, world, 1.f, d, 8);
    CHECK(!has(d, n, BEFORE) && has(d, n, AFTER) == 1 && has(d, n, DURING) == 2 && has(d, n, STONE) == 2 && has(d, n, STONE + 1) == 1);
    CHECK(has(d, n, STONE + N - 1) == 2);
    for (u32 i = 0; i < n; i++)
        for (u32 j = 0; j < i; j++) CHECK(d[i].slot != d[j].slot); /* each entry keeps a place of its own */
    n = osk_pieces_draw(&s, s_data, 0.8f, 1, 0x11, 0x22, world, 1.f, d, 8);
    CHECK(has(d, n, STONE + 1) == 2);
    /* over: the rubble, near or far, and nothing of the rest (it was missing here, with its collision in the way) */
    for (int near = 0; near < 2; near++) {
        n = osk_pieces_draw(&s, s_data, 1.f, near, 0x11, 0x22, world, 1.f, d, 8);
        CHECK(n == 1 && has(d, n, AFTER) == 2);
    }
    /* never past the caller's entries, and nothing out of a row without pieces */
    for (u32 cap = 0; cap < 5; cap++) CHECK(osk_pieces_draw(&s, s_data, 0.5f, 1, 1, 2, world, 1.f, d, cap) <= cap);
    OskRecPieces none = s;
    none.count = 0;
    CHECK(osk_pieces_draw(&none, s_data, 0.5f, 1, 1, 2, world, 1.f, d, 8) == 0);
    puts("world_pieces_test: ok");
    return 0;
}
