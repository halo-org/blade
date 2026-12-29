#define _POSIX_C_SOURCE 200809L
#include "encpads.h"
#include "../timer.h"

static uint64_t encpads(uint64_t x, uint64_t y) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i) h = encpads_sample(h, i, x, y);
    return h;
}

void bench_encpads(void) {
    uint64_t start;
    start = now_ns();
    measure("encode-31-offset-0", 128, start, encpads(31, 0), 0x60c71b842989e172);
    start = now_ns();
    measure("encode-31-offset-1", 128, start, encpads(31, 1), 0xac1fca4d28743f04);
    start = now_ns();
    measure("encode-31-offset-7", 128, start, encpads(31, 7), 0x2a65d463794c2c64);
    start = now_ns();
    measure("encode-31-offset-15", 128, start, encpads(31, 15), 0xd9033289fb035ba4);
    start = now_ns();
    measure("encode-47-offset-0", 128, start, encpads(47, 0), 0xc71091491e6e3b5a);
    start = now_ns();
    measure("encode-47-offset-1", 128, start, encpads(47, 1), 0x0c79833bb919fcec);
    start = now_ns();
    measure("encode-47-offset-7", 128, start, encpads(47, 7), 0x99d77fc1a10dafb8);
    start = now_ns();
    measure("encode-47-offset-15", 128, start, encpads(47, 15), 0x4d0d2c7fe17cd458);
    start = now_ns();
    measure("encode-48-offset-0", 128, start, encpads(48, 0), 0x2003dff2494070db);
    start = now_ns();
    measure("encode-48-offset-1", 128, start, encpads(48, 1), 0x3fb5d99d147017c3);
    start = now_ns();
    measure("encode-48-offset-7", 128, start, encpads(48, 7), 0xfd560a8d1c2b1f37);
    start = now_ns();
    measure("encode-48-offset-15", 128, start, encpads(48, 15), 0x9031a13396540757);
    start = now_ns();
    measure("encode-49-offset-0", 128, start, encpads(49, 0), 0xb651362f16688583);
    start = now_ns();
    measure("encode-49-offset-1", 128, start, encpads(49, 1), 0xf760f793df123973);
    start = now_ns();
    measure("encode-49-offset-7", 128, start, encpads(49, 7), 0x6d60db510d3880eb);
    start = now_ns();
    measure("encode-49-offset-15", 128, start, encpads(49, 15), 0x0f4a1b7d2c2a90fb);
}
