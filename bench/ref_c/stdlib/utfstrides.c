#include "utfstrides.h"

/* Place a separator after each ASCII run. Trim one byte at a time from
   the last separator, then restore it with an invalid trailing byte. */
uint64_t utfstrides_sample(uint64_t h, unsigned seed, unsigned n, unsigned width) {
    static const uint8_t mark[][4] = {
        {'!'}, {0xc2, 0xa2}, {0xe2, 0x82, 0xac}, {0xf0, 0x9f, 0x8c, 0x8d}
    };
    uint8_t text[175];
    size_t end = 0;
    for (unsigned i = 0; i < 5; ++i) {
        for (unsigned j = 0; j < n; ++j) text[end++] = 33 + (seed+13*i+j)%94;
        memcpy(text+end, mark[width-1], width);
        end += width;
    }
    for (size_t i = 0; i < end; ++i) h = fold(h, text[i]);
    for (unsigned i = 0; i <= width; ++i) h = fold(h, scalar_count(text, end-i));
    text[end-1] = 0xff;
    return fold(h, scalar_count(text, end));
}
