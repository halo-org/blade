#include "commonseq.h"

/* Keep the best subsequence for every pair of prefixes. A matching
   byte extends the diagonal, otherwise drop one of the two final bytes. */
uint64_t commonseq_sample(uint64_t h, unsigned seed, unsigned n, unsigned kinds) {
    check(seed < 64 && n && n <= 48 && kinds && kinds <= 256, "subsequence limits");
    uint8_t a[48], b[48];
    unsigned length[49][49] = {{0}};
    for (unsigned i = 0; i < n; ++i) {
        a[i] = (uint8_t)((7*i + 13*seed + (i*i + 5*i*seed)%41)%kinds);
        b[i] = (uint8_t)((11*i + 5*seed + 3 + (3*i*i + 7*i*seed)%67)%kinds);
        h = fold(fold(h, a[i]), b[i]);
    }
    for (unsigned i = 1; i <= n; ++i) {
        for (unsigned j = 1; j <= n; ++j) {
            unsigned up = length[i - 1][j], left = length[i][j - 1];
            length[i][j] = a[i - 1] == b[j - 1] ? length[i - 1][j - 1] + 1 :
                           up > left ? up : left;
        }
        h = fold(h, length[i][n]);
    }
    return h;
}
