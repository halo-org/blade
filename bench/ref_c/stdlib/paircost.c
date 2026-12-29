#include "paircost.h"

/* Net surplus at a cut must travel right. A deficit must come from the
   right. Optimal transport never sends units across a cut both ways. */
uint64_t paircost_sample(uint64_t h, unsigned seed, unsigned n, unsigned sites) {
    check(seed < 64 && n && n <= 64 && sites && sites <= 128, "transport limits");
    int delta[128] = {0}, balance = 0;
    for (unsigned i = 0; i < n; ++i) {
        unsigned x = (5*i + 7*seed + (i*i + seed*i)%79)%sites;
        unsigned y = (19*i + 3*seed + 1 + (2*i*i + seed*i)%53)%sites;
        ++delta[x];
        --delta[y];
        h = fold(fold(h, x), y);
    }
    unsigned right = 0, left = 0;
    for (unsigned i = 0; i < sites; ++i) {
        balance += delta[i];
        if (balance > 0) right += (unsigned)balance;
        else left += (unsigned)-balance;
    }
    check(!balance, "unbalanced transport");
    return fold(fold(h, right), left);
}
