#include "spellways.h"

/* Visit each embedding once and tally its last position. */
static void visit(const uint8_t *word, unsigned n, const uint8_t *goal,
                  unsigned width, unsigned start, unsigned *ends) {
    for (unsigned i = start; i + width <= n; ++i) {
        if (word[i] != goal[0]) continue;
        if (width == 1) ++ends[i];
        else visit(word, n, goal + 1, width - 1, i + 1, ends);
    }
}

uint64_t spellways_sample(uint64_t h, unsigned seed, unsigned n, unsigned width) {
    check(seed < 64 && n <= 20 && width && width <= 5 && width <= n, "spelling limits");
    uint8_t word[20], goal[5];
    for (unsigned i = 0; i < n; ++i) {
        word[i] = seed*(7 + i*(i + 1))%47%3;
        h = fold(h, word[i]);
    }
    for (unsigned i = 0; i < width; ++i) {
        unsigned extra = i + 1 == width && seed%4 == 2;
        goal[i] = (word[i*n/width] + extra)%3;
        h = fold(h, goal[i]);
    }
    unsigned ends[20] = {0}, total = 0;
    uint64_t last = 0;
    visit(word, n, goal, width, 0, ends);
    for (unsigned i = 0; i < n; ++i) {
        if (ends[i]) last |= UINT64_C(1) << i;
        total += ends[i];
        h = fold(h, total);
    }
    return fold(h, last);
}
