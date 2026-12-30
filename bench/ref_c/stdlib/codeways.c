#include "codeways.h"

/* From each prefix, send its count forward along valid one- and
   two-digit codes. A zero cannot start either kind of code. */
uint64_t codeways_sample(uint64_t h, unsigned seed, unsigned n, unsigned kinds) {
    check(seed < 64 && n && n <= 64 && kinds && kinds <= 10, "digit limits");
    unsigned digits[64];
    for (unsigned i = 0; i < n; ++i) {
        unsigned x = 11*seed + 3*i + (7*i*i + seed*i)%89;
        digits[i] = (seed + 3*i)%19 ? (1 + x%kinds)%10 : 0;
    }
    uint64_t ways[65] = {1};
    for (unsigned i = 0; i < n; ++i) {
        if (digits[i] == 0) continue;
        ways[i + 1] += ways[i];
        if (i + 1 < n && (digits[i] == 1 || (digits[i] == 2 && digits[i + 1] <= 6)))
            ways[i + 2] += ways[i];
    }
    for (unsigned i = 0; i < n; ++i) h = fold(fold(h, digits[i]), ways[i + 1]);
    return h;
}
