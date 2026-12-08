// Host test: osk_lowk_insert (bounded k-lowest selection used by the T-S1 texture downgrade scan).
// Regression for the HARDWARE run 4 crash: the 8th candidate was compared with the not-yet-written pri[k-1], could
// be skipped while the count still grew, and the downgrade loop then indexed R.slots with garbage.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "asset/lowk.h"

static int g_fail = 0;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%s:%d CHECK(%s)\n", __FILE__, __LINE__, #x); g_fail++; } } while (0)

static void run(const std::vector<float> &ps, u32 k, float garbage) {
    u32 idx[16];
    float pri[16];
    for (int i = 0; i < 16; i++) { idx[i] = 0xDEADBEEFu; pri[i] = garbage; } // uninitialised stack contents
    u32 n = 0;
    for (u32 i = 0; i < ps.size(); i++) n = osk_lowk_insert(idx, pri, n, k, i, ps[i]);
    std::vector<float> sorted(ps);
    std::sort(sorted.begin(), sorted.end());
    u32 want = (u32)std::min<size_t>(k, ps.size());
    CHECK(n == want);
    for (u32 j = 0; j < n; j++) {
        CHECK(idx[j] < ps.size());            // never a garbage slot index
        if (idx[j] >= ps.size()) return;
        CHECK(ps[idx[j]] == pri[j]);
        CHECK(pri[j] == sorted[j]);           // the k lowest, ascending
    }
}

int main() {
    // garbage below every priority: the old code skipped the 8th insert (p >= garbage) and left idx[7] = garbage
    run({5, 4, 3, 2, 1, 6, 7, 8, 9, 10}, 8, -1e30f);
    run({1, 2, 3, 4, 5, 6, 7, 8}, 8, -1e30f);
    run({1, 2, 3, 4, 5, 6, 7, 8}, 8, 1e30f);
    run({3, 1, 2}, 8, -1e30f);
    run({}, 8, 0.f);
    run({2, 2, 2, 2, 2, 2, 2, 2, 2, 1}, 8, -1e30f); // ties
    std::srand(1234);
    for (int t = 0; t < 2000; t++) {
        std::vector<float> ps(std::rand() % 40);
        for (auto &p : ps) p = (float)(std::rand() % 100) / 7.f;
        run(ps, 1 + std::rand() % 8, (t & 1) ? -1e30f : 1e30f);
    }
    if (g_fail) { std::fprintf(stderr, "%d failures\n", g_fail); return 1; }
    std::printf("asset_lowk_test OK\n");
    return 0;
}
