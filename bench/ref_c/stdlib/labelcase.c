#include "labelcase.h"

/* Only ASCII letters permit a change in bit 5. Wire equality ignores
   case for matching but the re-encoded AAAA question keeps that bit. */
uint64_t labelcase_sample(uint64_t h, unsigned seed, uint64_t width, uint64_t base) {
    uint8_t data[69] = {0};
    unsigned byte = (unsigned)base + seed%32;
    int letter = ('A' <= byte && byte <= 'Z') || ('a' <= byte && byte <= 'z');
    data[0] = (uint8_t)width;
    for (unsigned i = 0; i < width; ++i) data[i+1] = (uint8_t)('A' + i%26);
    data[1 + seed%width] = (uint8_t)(byte ^ 32);
    data[width+3] = 28;
    data[width+5] = 1;
    size_t size = width+6;
    h = fold(h, size+12);
    h = fold(h, letter ? size+12 : 0);
    h = fold(h, 0);
    h = fold(fold(h, size), size);
    for (size_t i = 0; i < sizeof data; ++i) h = fold(h, data[i]);
    return h;
}
