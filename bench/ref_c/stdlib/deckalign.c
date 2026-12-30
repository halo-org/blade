#include "deckalign.h"
#include "deal.h"

uint64_t deckalign_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    unsigned cards[32];
    h = deal(h, cards, seed, n, reach);
    unsigned most = 0, best = 0;
    for (unsigned shift = 0; shift < n; ++shift) {
        unsigned matches = 0;
        for (unsigned slot = 0; slot < n; ++slot)
            matches += cards[(slot + shift)%n] == slot;
        if (matches > most) {
            most = matches;
            best = shift;
        }
        h = fold(h, matches);
    }
    return fold(fold(h, most), best);
}
