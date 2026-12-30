#include "pulsemirror.h"
#include "pulses.h"

uint64_t pulsemirror_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    unsigned hits[32] = {0}, longest[32] = {0};
    /* Even centers lie on a bit. Odd centers lie between two bits. */
    for (unsigned center = 0; center < 2*n - 1; ++center) {
        unsigned left = center/2, right = (center+1)/2;
        while (right < n && bits[left] == bits[right]) {
            unsigned length = right - left + 1;
            ++hits[right];
            if (length > longest[right]) longest[right] = length;
            if (left == 0) break;
            --left;
            ++right;
        }
    }
    for (unsigned i = 0; i < n; ++i) h = fold(fold(h, hits[i]), longest[i]);
    return h;
}
