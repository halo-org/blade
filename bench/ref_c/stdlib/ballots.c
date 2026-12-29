#include "ballots.h"

/* With a nonempty term-one log only the last two candidate profiles
   are current. The first granted vote survives the restart. */
uint64_t ballots_sample(uint64_t h, unsigned seed, uint64_t n, uint64_t term) {
    unsigned winner = seed % 4 < 2 ? 3 : 2;
    h = fold(fold(h, term), winner == 2);
    h = fold(fold(h, winner == 3), winner == 2);
    h = fold(fold(h, winner), seed % (n+1));
    h = fold(fold(h, n), seed*37+n-1);
    unsigned advance = term != UINT64_MAX;
    h = fold(fold(h, advance), term+advance);
    return fold(fold(h, advance), advance ? 1 : winner);
}
