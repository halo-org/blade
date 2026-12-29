#include "sharedruns.h"

/* Visit the first string in reverse. Each match extends
   the common prefix one step along the diagonal in the previous row. */
uint64_t sharedruns_sample(uint64_t h, unsigned seed, unsigned n, unsigned kinds) {
    check(seed < 64 && n && n <= 33 && kinds && kinds <= 256, "shared run limits");
    uint8_t a[33], b[33];
    unsigned matches[34] = {0}, best[33] = {0}, pos[33];
    for (unsigned i = 0; i < n; ++i)
        a[i] = (uint8_t)((13*i + 7*seed + (i*i + seed*i)%61)%kinds);
    for (unsigned i = 0; i < n; ++i) {
        b[i] = (i + seed)%5 ? a[(i + seed)%n] : (uint8_t)((7*i + seed + 1)%kinds);
        h = fold(fold(h, a[i]), b[i]);
    }
    for (unsigned r = n; r; --r) {
        unsigned i = r - 1;
        pos[i] = n;
        for (unsigned j = 0; j < n; ++j) {
            matches[j] = a[i] == b[j] ? matches[j + 1] + 1 : 0;
            if (matches[j] > best[i]) {
                best[i] = matches[j];
                pos[i] = j;
            }
        }
    }
    for (unsigned i = 0; i < n; ++i) h = fold(fold(h, best[i]), pos[i]);
    return h;
}
