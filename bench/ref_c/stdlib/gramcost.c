#include "gramcost.h"

static void sort(uint8_t *letters, unsigned n) {
    for (unsigned i = 1; i < n; ++i) {
        uint8_t x = letters[i];
        unsigned j = i;
        while (j && letters[j - 1] > x) {
            letters[j] = letters[j - 1];
            --j;
        }
        letters[j] = x;
    }
}

uint64_t gramcost_sample(uint64_t h, unsigned seed, unsigned n, unsigned width) {
    check(seed < 64 && n <= 48 && width && width <= 12 && width <= n, "anagram limits");
    uint8_t word[48], goal[12];
    for (unsigned i = 0; i < n; ++i) {
        word[i] = (11*i + seed*5 + (seed*i*(i + 7) + i*i)%43)%9;
        h = fold(h, word[i]);
    }
    unsigned pos = seed%(n - width + 1);
    for (unsigned i = 0; i < width; ++i) goal[i] = word[pos + width - 1 - i];
    if (seed%2) goal[width - 1] = seed%4 == 3 ? 9 : (word[pos] + 2)%9;
    for (unsigned i = 0; i < width; ++i) h = fold(h, goal[i]);
    sort(goal, width);
    unsigned best = width;
    uint64_t starts = 0;
    for (unsigned i = 0; i + width <= n; ++i) {
        uint8_t letters[12];
        memcpy(letters, word + i, width);
        sort(letters, width);
        unsigned cost = width, j = 0;
        for (unsigned k = 0; k < width; ++k) {
            while (j < width && letters[j] < goal[k]) ++j;
            if (j < width && letters[j] == goal[k]) {
                --cost;
                ++j;
            }
        }
        h = fold(h, cost);
        if (cost < best) {
            starts = 0;
            best = cost;
        }
        if (cost == best) starts |= UINT64_C(1) << i;
    }
    return fold(fold(h, best), starts);
}
