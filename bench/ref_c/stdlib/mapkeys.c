#include "mapkeys.h"

/* The two byte-string keys share a prefix. The fixed map schema lets us
   predict item boundaries without a general incremental parser. */
static size_t key(uint8_t *p, unsigned width, unsigned seed, unsigned last) {
    unsigned header = width < 24 ? 1 : 2;
    p[0] = (uint8_t)(0x40 + (header == 1 ? width : 24));
    if (header == 2) p[1] = (uint8_t)width;
    for (unsigned j = 0; j < width; ++j) p[header+j] = (uint8_t)(seed+29*j);
    p[header+width-1] = (uint8_t)last;
    return header + width;
}

uint64_t paired_keys(uint64_t h, unsigned seed, unsigned width, unsigned mode) {
    uint8_t wire[140] = {0xa2};
    unsigned mark = seed % 254;
    size_t a = key(wire+1, width, seed, mark+1);
    wire[1+a] = 0xf4;
    unsigned other = width + (mode == 3);
    size_t b = key(wire+a+2, other, seed, mark+(mode == 0 ? 2 : mode == 2));
    wire[a+b+2] = 0xf5;
    size_t size = a+b+3;
    for (size_t j = 0; j < size; ++j) h = fold(h, wire[j]);
    int ordered = a < b || (a == b && memcmp(wire+1, wire+a+2, a) < 0);
    size_t ends[] = {1, 1+a, 2+a, 2+a+b, size};
    unsigned majors[] = {5, 2, 7, 2, 7};
    unsigned args[] = {2, width, 20, other, 21};
    size_t cut = seed % (size+1), pos = 0;
    unsigned depth = 0;
    int failed = 0;
    for (unsigned i = 0; i < 5; ++i) {
        if (ends[i] > cut) {
            h = fold(fold(fold(h, 0), pos), depth);
            cut = size;
        }
        pos = ends[i];
        depth = i != 4;
        failed = i == 3 && !ordered;
        h = fold(fold(fold(h, failed ? 4 : 1), pos), depth);
        if (failed) break;
        size_t payload = pos - (majors[i] == 2 ? args[i] : 0);
        h = fold(fold(fold(h, majors[i]), args[i]), payload);
    }
    /* After an ordering failure the bad status is sticky. */
    if (failed && seed % (size+1) < pos) return h;
    if (!failed && seed % (size+1) == size) h = fold(fold(fold(h, 0), pos), depth);
    return fold(fold(fold(h, failed ? 4 : 2), pos), depth);
}
