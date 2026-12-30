#define _POSIX_C_SOURCE 200809L
#include "flipdeck.h"
#include "../timer.h"

static uint64_t flipdeck(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = flipdeck_sample(h, i, n, reach);
    return h;
}

void bench_flipdeck(void) {
    uint64_t start;
    start = now_ns();
    measure("flipdeck-8-reach-4", 64, start, flipdeck(8, 4), 0x5d94b4ba0b1d1696);
    start = now_ns();
    measure("flipdeck-8-reach-5", 64, start, flipdeck(8, 5), 0x0246891ce5c5012f);
    start = now_ns();
    measure("flipdeck-8-reach-6", 64, start, flipdeck(8, 6), 0x58aee8e361855fb4);
    start = now_ns();
    measure("flipdeck-8-reach-8", 64, start, flipdeck(8, 8), 0x5b96e9a37e6a4af7);
    start = now_ns();
    measure("flipdeck-13-reach-4", 64, start, flipdeck(13, 4), 0x52fd349bbc315004);
    start = now_ns();
    measure("flipdeck-13-reach-5", 64, start, flipdeck(13, 5), 0x642b05c4b0f8fb36);
    start = now_ns();
    measure("flipdeck-13-reach-6", 64, start, flipdeck(13, 6), 0xdbfea3d0d4c3d373);
    start = now_ns();
    measure("flipdeck-13-reach-8", 64, start, flipdeck(13, 8), 0x08c051edb4034613);
    start = now_ns();
    measure("flipdeck-21-reach-4", 64, start, flipdeck(21, 4), 0xdc06057f78476163);
    start = now_ns();
    measure("flipdeck-21-reach-5", 64, start, flipdeck(21, 5), 0x286dbb625afaccf9);
    start = now_ns();
    measure("flipdeck-21-reach-6", 64, start, flipdeck(21, 6), 0x635cf0f0c5269580);
    start = now_ns();
    measure("flipdeck-21-reach-8", 64, start, flipdeck(21, 8), 0x5fc5fc574b3bb53b);
    start = now_ns();
    measure("flipdeck-32-reach-4", 64, start, flipdeck(32, 4), 0xfb2bfc8ae3642d02);
    start = now_ns();
    measure("flipdeck-32-reach-5", 64, start, flipdeck(32, 5), 0x51b08217af2ce847);
    start = now_ns();
    measure("flipdeck-32-reach-6", 64, start, flipdeck(32, 6), 0x5cda95913755fb2e);
    start = now_ns();
    measure("flipdeck-32-reach-8", 64, start, flipdeck(32, 8), 0xbcf6c224bd977a95);
}
