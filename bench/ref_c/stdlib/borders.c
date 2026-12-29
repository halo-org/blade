#include "borders.h"

/* Follow proper prefix links from the complete word. A damaged byte may
   leave a shorter match even when the nominal period no longer fits. */
uint64_t borders_sample(uint64_t h, unsigned seed, unsigned n, unsigned period) {
    check(seed < 64 && n && n <= 96 && period && period <= 13, "border limits");
    uint8_t data[96];
    unsigned link[97] = {0};
    for (unsigned i = 0; i < n; ++i) {
        data[i] = (uint8_t)(19*seed + 131*(i%period));
        if (seed % 3 && i == (seed*17 + 1)%n) data[i] ^= 128;
        if (!i) continue;
        unsigned k = link[i];
        while (k && data[k] != data[i]) k = link[k];
        link[i+1] = k + (data[k] == data[i]);
    }
    unsigned count = 0;
    for (unsigned k = link[n]; k; k = link[k]) {
        h = fold(h, k);
        ++count;
    }
    return fold(h, count);
}
