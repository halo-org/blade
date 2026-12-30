#include "triswap.h"

/* In a shortest sequence the first misplaced color can be fixed first.
   Try each misplaced copy of the required color and solve the suffix. */
static unsigned minimum(unsigned *a, const unsigned *want, unsigned n) {
    unsigned i = 0;
    while (i < n && a[i] == want[i]) ++i;
    if (i == n) return 0;
    unsigned best = n;
    for (unsigned j = i + 1; j < n; ++j) {
        if (a[j] != want[i] || a[j] == want[j]) continue;
        a[j] = a[i];
        unsigned cost = 1 + minimum(a + i + 1, want + i + 1, n - i - 1);
        a[j] = want[i];
        if (cost < best) best = cost;
    }
    return best;
}

uint64_t triswap_sample(uint64_t h, unsigned seed, unsigned n, unsigned bias) {
    check(seed < 64 && n && n <= 10 && bias <= 16, "color limits");
    unsigned a[10], want[10], count[3] = {0};
    for (unsigned i = 0; i < n; ++i) {
        unsigned x = (9*seed + 5*i + (7*i*i + 3*seed*i + 13)%103)%16;
        a[i] = x < bias ? 0 : 1 + x%2;
        ++count[a[i]];
        h = fold(h, a[i]);
    }
    for (unsigned i = 0; i < n; ++i)
        want[i] = i < count[0] ? 0 : i < count[0] + count[1] ? 1 : 2;
    return fold(h, minimum(a, want, n));
}
