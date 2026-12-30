#include "deckorbit.h"
#include "deal.h"

uint64_t deckorbit_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32], longest = 0;
    h = deal(h, cards, seed, n, reach);
    for (unsigned i = 0; i < n; ++i) {
        unsigned low = i, steps = 0, distance = 0;
        for (unsigned j = cards[i]; j != i; j = cards[j]) {
            ++steps;
            if (j < low) {
                low = j;
                distance = steps;
            }
        }
        h = fold(h, distance);
        if (distance > longest) longest = distance;
    }
    return fold(h, longest);
}
