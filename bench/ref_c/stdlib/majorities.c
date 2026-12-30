#include "majorities.h"

/* Only the new vote can overtake the current leader. A tie for
   first place always fails the strict majority test. */
uint64_t majorities_sample(uint64_t h, unsigned seed, unsigned n, unsigned bias) {
    check(seed < 64 && n && n <= 96 && bias <= 12, "majority limits");
    unsigned count[9] = {0}, leader = 0, wins = 0;
    for (unsigned i = 0; i < n; ++i) {
        unsigned x = 7*i + 13*seed + (11*i*i + 3*seed*i + 5)%127;
        unsigned token = x%12 < bias ? 0 : 1 + (x/12)%8;
        ++count[token];
        if (count[token] > count[leader]) leader = token;
        unsigned winner = 2*count[leader] > i + 1 ? leader : 9;
        wins += winner != 9;
        h = fold(fold(h, token), winner);
    }
    return fold(h, wins);
}
