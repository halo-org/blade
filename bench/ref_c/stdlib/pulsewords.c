#include "pulsewords.h"
#include "pulses.h"

uint64_t pulsewords_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    /* At most 32 * 33 / 2 nonempty words plus the root. */
    unsigned child[529][2] = {{0}}, visits[529] = {0}, used = 1;
    unsigned distinct[33] = {0}, single[33] = {0};
    for (unsigned i = 0; i < n; ++i) {
        unsigned node = 0;
        for (unsigned j = i; j < n; ++j) {
            unsigned *link = &child[node][bits[j]];
            if (!*link) *link = used++;
            node = *link;
            unsigned length = j-i+1;
            if (++visits[node] == 1) {
                ++distinct[length];
                ++single[length];
            } else if (visits[node] == 2) --single[length];
        }
    }
    for (unsigned k = 1; k <= n; ++k) h = fold(fold(h, distinct[k]), single[k]);
    return h;
}
