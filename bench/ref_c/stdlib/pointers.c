#include "pointers.h"

/* Keep the uncompressed suffix. Prepending a label models a new
   pointer to the entire previous name, without walking the packet. */
uint64_t pointers_sample(uint64_t h, unsigned i, unsigned width, unsigned depth) {
    uint8_t suffix[255] = {0};
    unsigned size = 1;
    for (unsigned link = 0; link < depth; ++link) {
        if (link >= 16 || size+width+1 > sizeof suffix) {
            h = fold(h, 0);
            continue;
        }
        memmove(suffix+width+1, suffix, size);
        suffix[0] = (uint8_t)width;
        for (unsigned j = 0; j < width; ++j)
            suffix[1+j] = (uint8_t)('A'+(i+link+j)%26);
        size += width+1;
        h = fold(h, width+3);
        for (unsigned j = 0; j < size; ++j) h = fold(h, suffix[j]);
    }
    return h;
}
