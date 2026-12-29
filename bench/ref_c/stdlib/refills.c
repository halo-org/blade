#include "refills.h"

/* Represent each logical bit as a byte. A forward cursor is sufficient
   during refill because no operation in that phase releases a slot. */
uint64_t refill_bits(uint64_t h, size_t width, unsigned stride, unsigned seed) {
    uint8_t taken[512];
    const size_t size = width*64;
    memset(taken, 1, size);
    size_t count = size;
    for (unsigned i = 0; i < 64; ++i) {
        size_t pos = (seed + stride*i) % (size+1);
        int changed = pos < size && taken[pos];
        if (changed) {
            taken[pos] = 0;
            --count;
        }
        h = fold(fold(h, changed), count);
    }
    size_t next = 0;
    for (unsigned i = 0; i < 64; ++i) {
        while (next < size && taken[next]) ++next;
        h = fold(h, next);
        if (next < size) {
            taken[next] = 1;
            ++count;
        }
        h = fold(h, count);
    }
    return h;
}
