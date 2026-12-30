#include "deal.h"

uint64_t deal(uint64_t h, unsigned *cards, unsigned seed, unsigned n, unsigned reach) {
    check(seed < 64 && n && n <= 32 && reach && reach <= 8, "deck limits");
    for (unsigned i = 0; i < n; ++i)
        cards[i] = i;
    for (unsigned i = 1; i < n; ++i) {
        unsigned width = i < reach ? i + 1 : reach;
        unsigned draw = (seed + 11)*(i + 7) + (seed*seed + 3*i*i + 17)*(i + 5)%127;
        unsigned j = i - draw%width;
        unsigned tmp = cards[i];
        cards[i] = cards[j];
        cards[j] = tmp;
    }
    for (unsigned i = 0; i < n; ++i)
        h = fold(h, cards[i]);
    return h;
}
