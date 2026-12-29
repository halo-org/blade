#include "jsoncuts.h"

/* Only the final code unit can fail. A lone low surrogate is rejected
   at its last digit. A non-hex byte fails as soon as it is seen. */
uint64_t jsoncuts_sample(uint64_t h, unsigned seed, uint64_t width, uint64_t mode) {
    static const char *const tail[] = {"\\n\\t\\/", "\\uD83D\\uDE00", "\\uDC00", "\\u12z4"};
    const char *text = tail[mode];
    size_t n = width + strlen(text) + 2;
    h = fold(h, '"');
    for (unsigned i = 0; i < width; ++i) h = fold(h, 'a'+(seed+i)%26);
    for (const char *s = text; *s; ++s) h = fold(h, (uint8_t)*s);
    h = fold(h, '"');
    size_t cut = seed % n;
    int good = mode < 2;
    size_t stop = good ? n : width + (mode == 2 ? 6 : 5);
    h = fold(fold(h, cut > stop ? 12 : 0), cut > stop ? stop : cut);
    h = fold(fold(h, good ? 6 : 12), stop);
    h = fold(fold(h, good ? 6 : 0), good ? n : 0);
    return fold(h, good ? 11 : 12);
}
