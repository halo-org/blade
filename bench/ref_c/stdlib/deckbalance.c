#include "deckbalance.h"
#include "deal.h"

/* Try the lighter hand first. Each remaining card can reduce the gap
   by at most its value. All final gaps have the same parity. */
static unsigned closest(const unsigned *cards, unsigned count,
                        unsigned remaining, unsigned gap) {
    if (gap >= remaining) return gap - remaining;
    unsigned value = cards[count-1] + 1;
    unsigned next = gap > value ? gap - value : value - gap;
    unsigned best = closest(cards, count-1, remaining - value, next);
    if (!gap || best <= 1) return best;
    unsigned other = closest(cards, count-1, remaining - value, gap + value);
    return best < other ? best : other;
}

uint64_t deckbalance_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32], sum = 0, total = 0;
    h = deal(h, cards, seed, n, reach);
    for (unsigned i = 0; i < n; ++i) {
        sum += cards[i] + 1;
        unsigned gap = closest(cards, i + 1, sum, 0);
        h = fold(h, gap);
        total += gap;
    }
    return fold(h, total);
}
