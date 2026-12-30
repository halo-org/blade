#include "freshspan.h"

uint64_t freshspan_sample(uint64_t h, unsigned seed, unsigned n, unsigned alphabet) {
    check(seed < 64 && n && n <= 64 && alphabet && alphabet <= 26, "alphabet limits");
    unsigned a[64], longest = 0;
    uint64_t ends = 0;
    for (unsigned i = 0; i < n; ++i) {
        a[i] = (5*seed + 23*i + (17*i*i + 3*seed*i + 11)%107)%alphabet;
        uint32_t seen = 0;
        unsigned length = 0;
        for (unsigned j = i + 1; j; --j) {
            uint32_t bit = UINT32_C(1) << a[j - 1];
            if (seen & bit) break;
            seen |= bit;
            ++length;
        }
        if (length > longest) { longest = length; ends = 0; }
        if (length == longest) ends |= UINT64_C(1) << i;
        h = fold(fold(h, a[i]), length);
    }
    return fold(fold(h, longest), ends);
}
