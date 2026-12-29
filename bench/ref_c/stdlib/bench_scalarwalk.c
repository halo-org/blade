#define _POSIX_C_SOURCE 200809L
#include "scalarwalk.h"
#include "../timer.h"

static uint64_t walks(unsigned pattern, unsigned width) {
    uint8_t text[12] = {0x61, 0xc2, 0x80};
    for (unsigned j = 0; j < width; ++j) text[j+3] = (uint8_t)(pattern >> (8*j));
    text[3+width] = 0;
    text[4+width] = 0x7f;
    uint64_t h = 1;
    for (unsigned i = 0; i < 2048; ++i) {
        text[0] = i % 128;
        h = scan_scalar_cuts(h, text, i % (6 + width));
    }
    return h;
}

void bench_scalarwalk(void) {
    uint64_t start;
    start = now_ns();
    measure("scalar-cut-one", 2048, start, walks(0x7e, 1), 0x8a6d85aea713749a);
    start = now_ns();
    measure("scalar-cut-stray", 2048, start, walks(0x80, 1), 0xeba63b728d3cb89a);
    start = now_ns();
    measure("scalar-cut-over-two", 2048, start, walks(0xbfc1, 2), 0xb8453103760fc801);
    start = now_ns();
    measure("scalar-cut-two", 2048, start, walks(0xbfdf, 2), 0x810061b164234201);
    start = now_ns();
    measure("scalar-cut-over-three", 2048, start, walks(0xbf9fe0, 3), 0xda86f6fc9ee959b5);
    start = now_ns();
    measure("scalar-cut-three", 2048, start, walks(0x80a0e0, 3), 0x2cda5d615d8e4052);
    start = now_ns();
    measure("scalar-cut-pre-gap", 2048, start, walks(0xbf9fed, 3), 0x3dd4be1f5015417e);
    start = now_ns();
    measure("scalar-cut-surrogate", 2048, start, walks(0x80a0ed, 3), 0xbd90c60c4d45e024);
    start = now_ns();
    measure("scalar-cut-post-gap", 2048, start, walks(0x8080ee, 3), 0x697fd4249101fa72);
    start = now_ns();
    measure("scalar-cut-bmp", 2048, start, walks(0xbfbfef, 3), 0x65ba42fb7ab75546);
    start = now_ns();
    measure("scalar-cut-over-four", 2048, start, walks(0xbfbf8ff0, 4), 0xe205a6d0627d4214);
    start = now_ns();
    measure("scalar-cut-four", 2048, start, walks(0x808090f0, 4), 0xb8e095c0bfecd2b6);
    start = now_ns();
    measure("scalar-cut-last", 2048, start, walks(0xbfbf8ff4, 4), 0x8ef0411901457591);
    start = now_ns();
    measure("scalar-cut-past", 2048, start, walks(0x808090f4, 4), 0x697252dfe173426a);
    start = now_ns();
    measure("scalar-cut-split", 2048, start, walks(0xa9c2e2, 3), 0x703f2c403fadd6a);
    start = now_ns();
    measure("scalar-cut-broken", 2048, start, walks(0x80419ff0, 4), 0xf7b6a1fb088474e7);
}
