#include "tandems.h"

uint64_t tandems_sample(uint64_t h, unsigned seed, unsigned n, unsigned period) {
    check(seed < 64 && n && n <= 40 && period && period <= 7, "tandem limits");
    uint8_t word[40];
    for (unsigned i = 0; i < n; ++i) {
        unsigned j = i%period;
        word[i] = (3*j + seed*(1 + j*j)%41)%13;
        if ((seed + 5*i)%11 < seed%3) word[i] ^= 128;
        h = fold(h, word[i]);
    }
    unsigned total = 0;
    for (unsigned length = 1; 2*length <= n; ++length) {
        uint64_t starts = 0;
        for (unsigned i = 0; i + 2*length <= n; ++i) {
            if (memcmp(word + i, word + i + length, length) != 0) continue;
            starts |= UINT64_C(1) << i;
            ++total;
        }
        h = fold(h, starts);
    }
    return fold(h, total);
}
