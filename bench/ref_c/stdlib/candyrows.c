#include "candyrows.h"

uint64_t candyrows_sample(uint64_t h, unsigned seed, unsigned n, unsigned levels) {
    check(seed < 64 && n && n <= 64 && levels && levels <= 19, "rating limits");
    unsigned rating[64], sweets[64] = {0}, total = 0;
    for (unsigned i = 0; i < n; ++i) {
        rating[i] = (11*i + 3*seed + (5*i + seed)*(i + 7)%59)%levels;
        h = fold(h, rating[i]);
    }
    /* Lower-rated neighbors are final before visiting this rating. */
    for (unsigned r = 0; r < levels; ++r) {
        for (unsigned i = 0; i < n; ++i) {
            if (rating[i] != r) continue;
            unsigned a = i && rating[i - 1] < r ? sweets[i - 1] : 0;
            unsigned b = i + 1 < n && rating[i + 1] < r ? sweets[i + 1] : 0;
            sweets[i] = 1 + (a > b ? a : b);
            total += sweets[i];
        }
    }
    for (unsigned i = 0; i < n; ++i) h = fold(h, sweets[i]);
    return fold(h, total);
}
