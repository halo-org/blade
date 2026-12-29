#define _POSIX_C_SOURCE 200809L
#include "alltokens.h"
#include "../timer.h"

static uint64_t alltokens(unsigned n, unsigned kinds) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = alltokens_sample(h, i, n, kinds);
    return h;
}

void bench_alltokens(void) {
    uint64_t start;
    start = now_ns();
    measure("alltokens-13-kinds-2", 64, start, alltokens(13, 2), 0x769a45ecc8b7e9ec);
    start = now_ns();
    measure("alltokens-13-kinds-3", 64, start, alltokens(13, 3), 0x1a2a26f24b9c8a68);
    start = now_ns();
    measure("alltokens-13-kinds-5", 64, start, alltokens(13, 5), 0x2d5f056c40182a22);
    start = now_ns();
    measure("alltokens-13-kinds-8", 64, start, alltokens(13, 8), 0x1bad8111233a6631);
    start = now_ns();
    measure("alltokens-25-kinds-2", 64, start, alltokens(25, 2), 0x72cdbda80fe06162);
    start = now_ns();
    measure("alltokens-25-kinds-3", 64, start, alltokens(25, 3), 0x80af9b556e40db5a);
    start = now_ns();
    measure("alltokens-25-kinds-5", 64, start, alltokens(25, 5), 0xda05faf314db0393);
    start = now_ns();
    measure("alltokens-25-kinds-8", 64, start, alltokens(25, 8), 0xb0800a98e8a4829d);
    start = now_ns();
    measure("alltokens-48-kinds-2", 64, start, alltokens(48, 2), 0x44a361c11fa30ca8);
    start = now_ns();
    measure("alltokens-48-kinds-3", 64, start, alltokens(48, 3), 0x3e0f6af0fcc211f2);
    start = now_ns();
    measure("alltokens-48-kinds-5", 64, start, alltokens(48, 5), 0x0759bb7992adc378);
    start = now_ns();
    measure("alltokens-48-kinds-8", 64, start, alltokens(48, 8), 0xd82fdb0c665315b3);
    start = now_ns();
    measure("alltokens-64-kinds-2", 64, start, alltokens(64, 2), 0x2d48e3beb5b074db);
    start = now_ns();
    measure("alltokens-64-kinds-3", 64, start, alltokens(64, 3), 0x0b86435b83541f6e);
    start = now_ns();
    measure("alltokens-64-kinds-5", 64, start, alltokens(64, 5), 0xad747c9f2deabc3c);
    start = now_ns();
    measure("alltokens-64-kinds-8", 64, start, alltokens(64, 8), 0xe72f13227e9bf705);
}
