#include "rimwalk.h"

/* The cursor indexes the compact list of survivors, not the original seats. */
uint64_t rimwalk_sample(uint64_t h, unsigned seed, unsigned n, unsigned stride) {
    check(seed < 64 && n && n <= 97 && stride && stride <= 61, "circle limits");
    unsigned seats[97];
    for (unsigned i = 0; i < n; ++i) seats[i] = i;
    unsigned cursor = seed % n;
    while (n) {
        cursor = (cursor + stride - 1 + seed % 3) % n;
        h = fold(h, seats[cursor]);
        --n;
        for (unsigned i = cursor; i < n; ++i) seats[i] = seats[i + 1];
    }
    return h;
}
