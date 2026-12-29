#include "alltokens.h"

/* Keep frequencies in a sliding window. The largest token is a spacer
   that occupies space but never satisfies a required token. */
uint64_t alltokens_sample(uint64_t h, unsigned seed, unsigned n, unsigned kinds) {
    check(seed < 64 && n && n <= 64 && kinds && kinds <= 8, "token limits");
    unsigned data[64], freq[9] = {0};
    unsigned left = 0, present = 0, best = 0;
    for (unsigned i = 0; i < n; ++i) {
        unsigned token = (13*i + 7*seed + (i*i + seed*i)%37)%(kinds+1);
        data[i] = token;
        if (!freq[token] && token < kinds) ++present;
        ++freq[token];
        unsigned length = 0;
        if (present == kinds) {
            while (data[left] == kinds || freq[data[left]] > 1) {
                --freq[data[left]];
                ++left;
            }
            length = i+1-left;
            if (!best || best > length) best = length;
        }
        h = fold(fold(h, token), length);
    }
    return fold(h, best);
}
