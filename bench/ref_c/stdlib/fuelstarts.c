#include "fuelstarts.h"

/* Work backward from an empty tank at the finish. At each starting
   point the reserve must also cover the portion before that point,
   after crediting the net fuel gained on the suffix. */
uint64_t fuelstarts_sample(uint64_t h, unsigned seed, unsigned n, unsigned cost) {
    check(seed < 64 && n && n <= 64 && cost <= 16, "fuel limits");
    int delta[64], need[64], balance = 0, reserve = 0;
    for (unsigned i = 0; i < n; ++i) {
        unsigned fuel = (7*seed + 31*i + (5*seed*i + i*i + 11)%97)%17;
        delta[i] = (int)fuel - (int)cost;
        h = fold(h, fuel);
    }
    for (unsigned j = n; j > 0; --j) {
        reserve -= delta[j - 1];
        if (reserve < 0) reserve = 0;
        need[j - 1] = reserve;
        balance += delta[j - 1];
    }
    int prefix = 0, low = 0;
    unsigned empty = 0;
    uint64_t feasible = 0;
    for (unsigned i = 0; i < n; ++i) {
        int wrap = -low - balance;
        int start = need[i] > wrap ? need[i] : wrap;
        h = fold(h, (uint64_t)start);
        empty += start == 0;
        if (!start) feasible |= UINT64_C(1) << i;
        balance -= delta[i];
        prefix += delta[i];
        if (prefix < low) low = prefix;
    }
    return fold(fold(h, feasible), empty);
}
