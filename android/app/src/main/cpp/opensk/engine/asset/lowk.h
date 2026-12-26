/* Bounded "k lowest" selection used by residency scans (T-S1 downgrade). Header-only so it is unit-testable. */
#ifndef OSK_ASSET_LOWK_H
#define OSK_ASSET_LOWK_H
#include <osk/types.h>

/* Inserts (item, p) into idx/pri, which hold the n lowest priorities seen so far in ascending order (n <= k).
 * Returns the new count. Never reads an unfilled slot: once n == k, p is compared with pri[k - 1] only when it is
 * valid (HARDWARE run 4 crash: the old inline version compared with pri[k - 1] while filling it, skipped the write
 * and left idx[k - 1] uninitialised). */
static inline u32 osk_lowk_insert(u32 *idx, f32 *pri, u32 n, u32 k, u32 item, f32 p) {
    u32 j;
    if (n < k) {
        j = n++;
    } else {
        if (p >= pri[k - 1]) return n;
        j = k - 1;
    }
    while (j > 0 && pri[j - 1] > p) {
        idx[j] = idx[j - 1];
        pri[j] = pri[j - 1];
        j--;
    }
    idx[j] = item;
    pri[j] = p;
    return n;
}
#endif
