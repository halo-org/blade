#include "slidemoves.h"

/* memmove preserves the same snapshot even when only one byte of the
   source lies outside the destination. Include unchanged bytes too. */
static uint64_t move(uint64_t h, uint8_t *data, unsigned end, unsigned dest,
                     unsigned room, unsigned src, unsigned n) {
    unsigned moved = n <= room && n <= 4096 ? n : 0;
    memmove(data + dest, data + src, moved);
    h = fold(h, moved);
    for (unsigned i = 0; i < end; ++i) h = fold(h, data[i]);
    return h;
}

uint64_t slidemoves_sample(uint64_t h, unsigned seed, unsigned n, unsigned gap) {
    uint8_t data[4224] = {0};
    unsigned end = n + gap;
    for (unsigned i = 0; i < end; ++i) data[i] = i*17 + i/64 + seed*13;
    h = move(h, data, end, gap, n-1, 0, n);
    h = move(h, data, end, gap, n, 0, n);
    memset(data, seed+201, gap);
    return move(h, data, end, 0, n, gap, n < 4096 ? n : 4096);
}
