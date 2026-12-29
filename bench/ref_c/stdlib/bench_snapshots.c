#define _POSIX_C_SOURCE 200809L
#include "snapshots.h"
#include "../timer.h"

static uint64_t snapshots(enum sum_kind kind, unsigned stride) {
    uint64_t h = 1;
    uint8_t data[256];
    for (unsigned j = 0; j < sizeof data; ++j) data[j] = j*73+19;
    for (unsigned i = 0; i < 512; ++i) {
        data[0] = i;
        uint64_t state = start_sum(kind);
        for (unsigned j = 0; j < 8; ++j) {
            unsigned n = (i+j*stride)%257;
            state = extend_sum(kind, state, data, n);
            h = fold(h, finish_sum(kind, state));
        }
    }
    return h;
}

void bench_snapshots(void) {
    uint64_t start;
    start = now_ns();
    measure("snapshot-ieee-repeat", 512, start, snapshots(sum_ieee, 0), 0x3de188069aeee222);
    start = now_ns();
    measure("snapshot-ieee-grow", 512, start, snapshots(sum_ieee, 1), 0xc1cee7f3db2ad12f);
    start = now_ns();
    measure("snapshot-ieee-shrink", 512, start, snapshots(sum_ieee, 256), 0xf09e035ac0ddbe7e);
    start = now_ns();
    measure("snapshot-ieee-scatter", 512, start, snapshots(sum_ieee, 67), 0xb306ba76bac3e09e);
    start = now_ns();
    measure("snapshot-castagnoli-repeat", 512, start, snapshots(sum_castagnoli, 0), 0xabf9456b2d27283c);
    start = now_ns();
    measure("snapshot-castagnoli-grow", 512, start, snapshots(sum_castagnoli, 1), 0x167db450bdb04da7);
    start = now_ns();
    measure("snapshot-castagnoli-shrink", 512, start, snapshots(sum_castagnoli, 256), 0x3a0a07f8d9f0c570);
    start = now_ns();
    measure("snapshot-castagnoli-scatter", 512, start, snapshots(sum_castagnoli, 67), 0x32d7da4d195c5270);
    start = now_ns();
    measure("snapshot-adler-repeat", 512, start, snapshots(sum_adler, 0), 0xc7720c59022e0a6c);
    start = now_ns();
    measure("snapshot-adler-grow", 512, start, snapshots(sum_adler, 1), 0x531cd408a1f64612);
    start = now_ns();
    measure("snapshot-adler-shrink", 512, start, snapshots(sum_adler, 256), 0x280f9bf65aa5fbed);
    start = now_ns();
    measure("snapshot-adler-scatter", 512, start, snapshots(sum_adler, 67), 0xef586e4ff313671d);
    start = now_ns();
    measure("snapshot-fnv-repeat", 512, start, snapshots(sum_fnv, 0), 0x6792d4481b11e731);
    start = now_ns();
    measure("snapshot-fnv-grow", 512, start, snapshots(sum_fnv, 1), 0x111f7f4ff52adcf);
    start = now_ns();
    measure("snapshot-fnv-shrink", 512, start, snapshots(sum_fnv, 256), 0x7b714cbc7937dee1);
    start = now_ns();
    measure("snapshot-fnv-scatter", 512, start, snapshots(sum_fnv, 67), 0x5f2820a7f10e8c4d);
}
