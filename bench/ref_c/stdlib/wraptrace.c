#include "wraptrace.h"

/* The first record leaves the head near the end of a 65-byte ring.
   Build the next frame directly in wire order, without a circular copy. */
static void put(uint8_t *dst, unsigned width, uint64_t x) {
    while (width--) {
        *dst++ = (uint8_t)x;
        x >>= 8;
    }
}

static uint64_t event(uint64_t h, unsigned seed, unsigned n, int present) {
    uint64_t seq = (UINT64_C(1) << 32) + seed;
    h = fold(fold(h, present ? seq : 0), present ? UINT64_MAX-seed : 0);
    h = fold(fold(fold(h, present ? 17*seed : 0), present ? 42 : 777), n);
    for (unsigned i = 0; i < 32; ++i) {
        unsigned b = i < n ? (seed+29*i) & 255 : 0;
        h = fold(h, !present && !i ? 0xa5 : b);
    }
    return h;
}

uint64_t wraptrace_sample(uint64_t h, unsigned seed, uint64_t length, uint64_t mode) {
    uint8_t frame[64];
    if (length > 32) abort();
    unsigned head = 34 + seed%31, n = (unsigned)length;
    uint64_t seq = (UINT64_C(1) << 32) + seed;
    h = fold(fold(fold(h, head), (head+32+n)%65), seq+1);
    h = event(h, seed, n, 1);
    put(frame+8, 8, mode == 3 ? UINT64_MAX : seq);
    put(frame+16, 8, UINT64_MAX-seed);
    put(frame+24, 4, 17*seed);
    put(frame+28, 2, 42);
    frame[30] = (uint8_t)(n ^ (mode == 2));
    frame[31] = 1;
    for (unsigned i = 0; i < n; ++i) frame[32+i] = (uint8_t)(seed+29*i);
    uint64_t sum = UINT64_C(0xcbf29ce484222325);
    for (unsigned i = 8; i < 32+n; ++i) sum = fold(sum, frame[i]);
    put(frame, 8, sum);
    if (mode == 1) frame[24] ^= 1;
    for (unsigned i = 0; i < 32+n; ++i) h = fold(h, frame[i]);
    return event(fold(h, mode == 0), seed, mode ? 0 : n, mode == 0);
}
