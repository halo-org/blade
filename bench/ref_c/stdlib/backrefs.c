#include "backrefs.h"

/* A match emits a periodic extension of the current suffix. Resolve
   each byte to a literal index, including bytes in the second match
   whose source lies in the first match. */
uint64_t backrefs_sample(uint64_t h, unsigned i, unsigned gap, unsigned width) {
    unsigned prefix = gap+width;
    unsigned distance = 1+i%prefix;
    h = fold(h, prefix+32);
    for (unsigned j = 0; j < prefix+32; ++j) {
        unsigned origin = j < prefix ? j : prefix-distance+(j-prefix)%distance;
        h = fold(h, (uint8_t)(i + 37*(origin%gap)));
    }
    return h;
}
