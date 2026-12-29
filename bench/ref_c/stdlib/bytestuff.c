#include "bytestuff.h"

uint64_t bytestuff_sample(uint64_t h, unsigned seed, unsigned n, unsigned gap) {
    uint8_t raw[253], encoded[254], recovered[253];
    check(n <= sizeof raw && gap, "zero stuffing limits");
    for (unsigned i = 0; i < n; ++i)
        raw[i] = (seed+i)%gap ? 1 + (17*seed + 73*i)%255 : 0;
    unsigned count_at = 0;
    for (unsigned i = 0; i < n; ++i) {
        if (raw[i]) encoded[i+1] = raw[i];
        else {
            encoded[count_at] = (uint8_t)(i + 1 - count_at);
            count_at = i + 1;
        }
    }
    encoded[count_at] = (uint8_t)(n + 1 - count_at);
    h = fold(h, n+1);
    for (unsigned i = 0; i <= n; ++i) h = fold(h, encoded[i]);

    unsigned left = encoded[0] - 1;
    for (unsigned i = 1; i <= n; ++i) {
        if (left) {
            recovered[i-1] = encoded[i];
            --left;
        } else {
            recovered[i-1] = 0;
            left = encoded[i] - 1;
        }
    }
    check(!left && !memcmp(raw, recovered, n), "binary frame round trip");
    for (unsigned i = 0; i < n; ++i) h = fold(h, recovered[i]);
    return h;
}
