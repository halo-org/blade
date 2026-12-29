#define _POSIX_C_SOURCE 200809L
#include "pumps.h"
#include "../timer.h"

static uint64_t pumps(size_t writer, size_t ring, size_t period, size_t burst) {
    uint8_t source[64];
    for (unsigned i = 0; i < sizeof source; ++i) source[i] = 11 + 37*i;
    struct pump_queue c = {0};
    uint64_t h = 1;
    for (unsigned i = 0; i < 4096; ++i) {
        size_t demand = i%period ? 0 : burst;
        h = transfer_tick(h, &c, writer, ring, source + i%32, (i*17)%33, demand);
        h = fold(fold(h, c.ready), i%64 < c.ready ? c.data[i%64] : 256);
        h = fold(h, c.pending);
        for (size_t j = 0; j < c.pending; ++j) h = fold(h, c.data[c.ready+j]);
    }
    return h;
}

void bench_pumps(void) {
    uint64_t start;
    start = now_ns();
    measure("pump-one", 4096, start, pumps(1, 1, 1, 1), 0xed079d78818c8ff5);
    start = now_ns();
    measure("pump-serialized", 4096, start, pumps(1, 32, 12, 11), 0xb8b3372f7a388a);
    start = now_ns();
    measure("pump-pinched", 4096, start, pumps(32, 1, 1, 7), 0x3f69d25e725b27b2);
    start = now_ns();
    measure("pump-double", 4096, start, pumps(2, 2, 1, 2), 0x81eceb0e69401d0d);
    start = now_ns();
    measure("pump-prime", 4096, start, pumps(13, 23, 3, 7), 0xd7473456f7c236a0);
    start = now_ns();
    measure("pump-expand", 4096, start, pumps(7, 31, 4, 32), 0x46c699f64f405381);
    start = now_ns();
    measure("pump-compact", 4096, start, pumps(31, 7, 4, 32), 0x74a0d09959a121f5);
    start = now_ns();
    measure("pump-short", 4096, start, pumps(64, 64, 1, 3), 0xb5af377d0af52253);
    start = now_ns();
    measure("pump-even", 4096, start, pumps(32, 32, 1, 32), 0xf34c37d36d81637d);
    start = now_ns();
    measure("pump-blocked", 4096, start, pumps(64, 32, 17, 7), 0xc07aff458b665c57);
    start = now_ns();
    measure("pump-saturate", 4096, start, pumps(64, 64, 32, 32), 0x190bcd2ff30ac20);
    start = now_ns();
    measure("pump-underfill", 4096, start, pumps(5, 64, 1, 32), 0x18367dece3fd9dc5);
    start = now_ns();
    measure("pump-burst", 4096, start, pumps(64, 17, 5, 31), 0xd3e7e5df1ef310cf);
    start = now_ns();
    measure("pump-odd", 4096, start, pumps(33, 63, 2, 29), 0xf2103215526cc88);
    start = now_ns();
    measure("pump-adjacent", 4096, start, pumps(31, 32, 3, 16), 0xbec25a5ae196abb7);
    start = now_ns();
    measure("pump-stalled", 4096, start, pumps(3, 61, 13, 23), 0x28051865b420ffaf);
}
