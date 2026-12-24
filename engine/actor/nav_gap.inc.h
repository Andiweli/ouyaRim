/* engine/actor/nav: where one piece of an interior's mesh ends a step from the next one, with no link between them in the
 * game's data (Kilkreath's upper gallery, 50 units off the stair to it). People do not go there; a player walks over it, and so
 * must the test player. Computer build only; textually included by nav.c. */
#ifndef OSK_VITA
int osk_nav_gap(const f32 from[3], const f32 to[3], f32 drop, int (*clear)(void *user, const f32 a[3], const f32 b[3]), void *user,
                f32 a[3], f32 b[3]) {
    u32 s, g;
    f32 z, snap[3];
    if (!N.ok || (!locate(from, &s, &z) && !locate_within(from, 512.f, 160.f, &s, &z, snap)) ||
        (!locate(to, &g, &z) && !locate_within(to, 256.f, 160.f, &g, &z, snap)) || s >> SLOT_SHIFT != g >> SLOT_SHIFT) return 0;
    const u32 slot = s & ~TRI_MASK, n = N.slots[s >> SLOT_SHIFT].h->tri_count;
    typedef struct Edge { u32 tri; f32 m[3]; } Edge;
    u8 *in = calloc(n, 1); /* 1: he gets there; 2: from there one gets to `to` */
    u32 *open = malloc((size_t)n * 4u);
    Edge *rim = malloc((size_t)n * 3u * sizeof *rim);
    int found = 0;
    if (in && open && rim) {
        u32 rims = 0;
        for (u32 t = 0; t < n; t++)
            for (int k = 0; k < 3; k++) {
                if (neighbour_any(slot | t, k) != 0xFFFFFFFFu) continue;
                f32 p[3], q[3];
                edge_points(slot | t, k, p, q);
                rim[rims].tri = t;
                for (int c = 0; c < 3; c++) rim[rims].m[c] = 0.5f * (p[c] + q[c]);
                rims++;
            }
        u32 seeds = 1;
        for (int round = 0; round < 8 && seeds && !found; round++) {
            /* first what he reaches, then the goal's piece, then piece by piece whatever lies a step off that */
            const u8 mark = round ? 2 : 1;
            u32 head = 0, tail = round > 1 ? seeds : 1;
            if (round < 2) open[0] = (round ? g : s) & TRI_MASK;
            if (round == 1 && in[open[0]]) break; /* there is a way */
            for (u32 i = 0; i < tail; i++) in[open[i]] = mark;
            while (head < tail) {
                const u32 id = slot | open[head++];
                for (int k = 0; k < 3; k++) {
                    const u32 o = round ? neighbour_any(id, k) : neighbour(id, k);
                    f32 p[3], q[3], m[3];
                    if (o == 0xFFFFFFFFu || (o & ~TRI_MASK) != slot || in[o & TRI_MASK]) continue;
                    edge_points(id, k, p, q);
                    for (int c = 0; c < 3; c++) m[c] = 0.5f * (p[c] + q[c]);
                    if (obst_blocks(m)) continue;
                    in[o & TRI_MASK] = mark, open[tail++] = o & TRI_MASK;
                }
            }
            seeds = round ? 0 : 1;
            f32 best = 1e30f;
            for (u32 i = 0; round && i < rims; i++) {
                if (in[rim[i].tri] != 2) continue;
                for (u32 j = 0; j < rims; j++) {
                    const u8 w = in[rim[j].tri];
                    const f32 dx = rim[i].m[0] - rim[j].m[0], dy = rim[i].m[1] - rim[j].m[1], d2 = dx * dx + dy * dy;
                    const f32 fall = rim[j].m[2] - rim[i].m[2];
                    if (w == 2 || (w && d2 >= best) ||
                        !(fabsf(fall) <= 70.f ? d2 <= 150.f * 150.f : fall > 0.f && fall <= drop && d2 <= 420.f * 420.f) ||
                        !clear(user, rim[j].m, rim[i].m)) continue;
                    if (w) best = d2, found = 1, memcpy(a, rim[j].m, 12), memcpy(b, rim[i].m, 12);
                    else in[rim[j].tri] = 2, open[seeds++] = rim[j].tri;
                }
            }
        }
    }
    free(in), free(open), free(rim);
    return found;
}
#endif
