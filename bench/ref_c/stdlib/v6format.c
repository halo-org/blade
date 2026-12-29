#include "v6format.h"
#include <stdio.h>

/* Search candidate lengths from longest to shortest, stopping at the
   first all-zero span. A single zero group must not be abbreviated. */
static size_t render(const unsigned words[8], char text[64]) {
    unsigned start = 8, end = 8;
    for (unsigned width = 8; width >= 2 && start == 8; --width) {
        for (unsigned i = 0; i+width <= 8; ++i) {
            unsigned j = 0;
            while (j < width && !words[i+j]) ++j;
            if (j == width) {
                start = i;
                end = i+width;
                break;
            }
        }
    }
    size_t n = 0;
    for (unsigned i = 0; i < 8;) {
        if (i == start) {
            text[n++] = ':';
            text[n++] = ':';
            i = end;
        } else {
            if (n && text[n-1] != ':') text[n++] = ':';
            n += (size_t)snprintf(text+n, 64-n, "%x", words[i++]);
        }
    }
    return n;
}

uint64_t v6format_sample(uint64_t h, unsigned seed, uint64_t gap, uint64_t room) {
    unsigned words[8];
    unsigned first = (unsigned)(seed % (9-gap));
    unsigned keep = 1 + seed%8;
    for (unsigned i = 0; i < 8; ++i) {
        int zero = i >= 6 || (i >= first && i < first+gap);
        words[i] = zero ? 0 : 1 + (seed*257 + 4093*i) % 65534;
    }
    char text[64];
    uint8_t out[45];
    memset(out, 165, sizeof out);
    size_t n = render(words, text);
    if (n > (seed+room)%44) n = 0;
    memcpy(out+1, text, n);
    h = fold(h, n);
    for (size_t i = 0; i < sizeof out; ++i) h = fold(h, out[i]);
    uint64_t halves[2] = {0};
    for (unsigned i = 0; i < 8; ++i) {
        if (i >= keep) words[i] = 0;
        halves[i/4] = halves[i/4] << 16 | words[i];
    }
    n = render(words, text);
    n += (size_t)snprintf(text+n, sizeof text-n, "/%u", 16*keep);
    memcpy(out+1, text, n);
    h = fold(h, n);
    for (size_t i = 0; i < sizeof out; ++i) h = fold(h, out[i]);
    return fold(fold(fold(fold(h, 6), 16*keep), halves[0]), halves[1]);
}
