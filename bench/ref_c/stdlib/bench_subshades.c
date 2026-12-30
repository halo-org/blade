#define _POSIX_C_SOURCE 200809L
#include "subshades.h"
#include "../timer.h"

static uint64_t subshades(unsigned n, unsigned palette) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = subshades_sample(h, i, n, palette);
    return h;
}

void bench_subshades(void) {
    uint64_t start;
    start = now_ns();
    measure("subshades-4-palette-1", 64, start, subshades(4, 1), 0xa88ec458ad2c5f98);
    start = now_ns();
    measure("subshades-4-palette-3", 64, start, subshades(4, 3), 0x1a570284955adb24);
    start = now_ns();
    measure("subshades-4-palette-12", 64, start, subshades(4, 12), 0x19b502d0dcde3300);
    start = now_ns();
    measure("subshades-4-palette-32", 64, start, subshades(4, 32), 0x79124ba9682c34fb);
    start = now_ns();
    measure("subshades-11-palette-1", 64, start, subshades(11, 1), 0xdbdffb574a630119);
    start = now_ns();
    measure("subshades-11-palette-3", 64, start, subshades(11, 3), 0x6c83540ceccbeeec);
    start = now_ns();
    measure("subshades-11-palette-12", 64, start, subshades(11, 12), 0x86455a70f776b4c8);
    start = now_ns();
    measure("subshades-11-palette-32", 64, start, subshades(11, 32), 0xa9580ffa9e1d8448);
    start = now_ns();
    measure("subshades-24-palette-1", 64, start, subshades(24, 1), 0x02b38a65f0fe0999);
    start = now_ns();
    measure("subshades-24-palette-3", 64, start, subshades(24, 3), 0x9c6d56a56e53e184);
    start = now_ns();
    measure("subshades-24-palette-12", 64, start, subshades(24, 12), 0x04963d04ee9b8ad4);
    start = now_ns();
    measure("subshades-24-palette-32", 64, start, subshades(24, 32), 0x0fff06df635201c5);
    start = now_ns();
    measure("subshades-48-palette-1", 64, start, subshades(48, 1), 0x870bb9ba732ef52c);
    start = now_ns();
    measure("subshades-48-palette-3", 64, start, subshades(48, 3), 0x41d8b77df82552f2);
    start = now_ns();
    measure("subshades-48-palette-12", 64, start, subshades(48, 12), 0x68ae79b4086b2d7c);
    start = now_ns();
    measure("subshades-48-palette-32", 64, start, subshades(48, 32), 0xd5aeafa749419144);
}
