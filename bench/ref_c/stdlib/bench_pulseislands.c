#define _POSIX_C_SOURCE 200809L
#include "pulseislands.h"
#include "../timer.h"

static uint64_t pulseislands(unsigned n, unsigned level) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = pulseislands_sample(h, i, n, level);
    return h;
}

void bench_pulseislands(void) {
    uint64_t start;
    start = now_ns();
    measure("pulseislands-7-level-2", 64, start, pulseislands(7, 2), 0xce47780da130d5c6);
    start = now_ns();
    measure("pulseislands-7-level-5", 64, start, pulseislands(7, 5), 0x0ab5398bca5993d8);
    start = now_ns();
    measure("pulseislands-7-level-9", 64, start, pulseislands(7, 9), 0xe96b2e2cb80be80d);
    start = now_ns();
    measure("pulseislands-7-level-14", 64, start, pulseislands(7, 14), 0xaea4a845a9c663cb);
    start = now_ns();
    measure("pulseislands-13-level-2", 64, start, pulseislands(13, 2), 0xe5dafb3872a95391);
    start = now_ns();
    measure("pulseislands-13-level-5", 64, start, pulseislands(13, 5), 0xe011ef1442454f52);
    start = now_ns();
    measure("pulseislands-13-level-9", 64, start, pulseislands(13, 9), 0x65780b084edfd499);
    start = now_ns();
    measure("pulseislands-13-level-14", 64, start, pulseislands(13, 14), 0xc8025ec64f568ae7);
    start = now_ns();
    measure("pulseislands-20-level-2", 64, start, pulseislands(20, 2), 0x5bf135bf65ef70e0);
    start = now_ns();
    measure("pulseislands-20-level-5", 64, start, pulseislands(20, 5), 0x01deefb0ba453afe);
    start = now_ns();
    measure("pulseislands-20-level-9", 64, start, pulseislands(20, 9), 0xf225520f4be40f19);
    start = now_ns();
    measure("pulseislands-20-level-14", 64, start, pulseislands(20, 14), 0x04b68c37a5d28b57);
    start = now_ns();
    measure("pulseislands-32-level-2", 64, start, pulseislands(32, 2), 0xbe523e8d12a5c373);
    start = now_ns();
    measure("pulseislands-32-level-5", 64, start, pulseislands(32, 5), 0x770f35a3f1e03a6c);
    start = now_ns();
    measure("pulseislands-32-level-9", 64, start, pulseislands(32, 9), 0x7934166a3c4b7c6d);
    start = now_ns();
    measure("pulseislands-32-level-14", 64, start, pulseislands(32, 14), 0x75f895c5d5831830);
}
