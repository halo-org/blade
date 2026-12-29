#define _POSIX_C_SOURCE 200809L
#include "intersect.h"
#include "../timer.h"

static uint64_t intersect(unsigned x, unsigned y) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i) h = intersect_rows(h, i, x, y);
    return h;
}

void bench_intersect(void) {
    uint64_t start;
    start = now_ns();
    measure("intersect-15-mod-1", 128, start, intersect(15, 1), 0x7ce3250619f1d971);
    start = now_ns();
    measure("intersect-15-mod-7", 128, start, intersect(15, 7), 0x72af80c8b7cec931);
    start = now_ns();
    measure("intersect-15-mod-29", 128, start, intersect(15, 29), 0x5fe5f27eb873bb19);
    start = now_ns();
    measure("intersect-15-mod-251", 128, start, intersect(15, 251), 0x347048c77bbdd012);
    start = now_ns();
    measure("intersect-16-mod-1", 128, start, intersect(16, 1), 0x10db5a65e69add01);
    start = now_ns();
    measure("intersect-16-mod-7", 128, start, intersect(16, 7), 0xc5ce2baa94a8a779);
    start = now_ns();
    measure("intersect-16-mod-29", 128, start, intersect(16, 29), 0x70c30b1d4690d094);
    start = now_ns();
    measure("intersect-16-mod-251", 128, start, intersect(16, 251), 0x218a39e16e1a5f62);
    start = now_ns();
    measure("intersect-17-mod-1", 128, start, intersect(17, 1), 0x67c58eddb1dc409);
    start = now_ns();
    measure("intersect-17-mod-7", 128, start, intersect(17, 7), 0x841cc36ccdafcf3);
    start = now_ns();
    measure("intersect-17-mod-29", 128, start, intersect(17, 29), 0x872941fdde541f31);
    start = now_ns();
    measure("intersect-17-mod-251", 128, start, intersect(17, 251), 0xae209f87dfe02355);
    start = now_ns();
    measure("intersect-96-mod-1", 128, start, intersect(96, 1), 0x38a0f3bc7265e432);
    start = now_ns();
    measure("intersect-96-mod-7", 128, start, intersect(96, 7), 0xaa2e6be25742ed7c);
    start = now_ns();
    measure("intersect-96-mod-29", 128, start, intersect(96, 29), 0x6f1b47722f25fa5e);
    start = now_ns();
    measure("intersect-96-mod-251", 128, start, intersect(96, 251), 0x74d7b003761d9727);
}
