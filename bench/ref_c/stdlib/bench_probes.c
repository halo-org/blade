#define _POSIX_C_SOURCE 200809L
#include "probes.h"
#include "../timer.h"

static uint64_t ticket(unsigned id, uint64_t stride) {
    return 63 + stride*id;
}

static uint64_t probes(unsigned capacity, unsigned initial, uint64_t stride, unsigned lag) {
    uint64_t h = 1;
    for (unsigned batch = 0; batch < 128; ++batch) {
        struct dictionary d = {.capacity=capacity};
        for (unsigned i = 0; i < initial; ++i)
            check(dict_put(&d, ticket(i, stride), i), "initial map population");
        uint64_t ids[96], state = batch;
        for (unsigned i = 0; i < 96; ++i) ids[i] = random64(&state) % (capacity+3);
        for (unsigned i = 0; i < 96; ++i) {
            unsigned id = ids[i];
            uint64_t key = ticket(id, stride), v;
            int found = dict_get(&d, key, &v);
            h = fold(fold(fold(h, key), found), v);
            h = fold(h, dict_put(&d, key, 96*batch+i));
            if (lag && i%3 == 0) {
                uint64_t victim = ticket((id+lag) % (capacity+3), stride);
                h = fold(h, dict_delete(&d, victim));
            }
            h = fold(h, d.size);
        }
    }
    return h;
}

void bench_probes(void) {
    uint64_t start;
    start = now_ns();
    measure("probe-one", 128, start, probes(1, 0, UINT64_C(1), 0), 0xfacdf8cd458dcae);
    start = now_ns();
    measure("probe-single-full", 128, start, probes(1, 1, UINT64_C(1), 1), 0xdeb04ecdd9230db3);
    start = now_ns();
    measure("probe-empty", 128, start, probes(8, 0, UINT64_C(1), 0), 0xd332ef895cbbf04b);
    start = now_ns();
    measure("probe-sparse", 128, start, probes(8, 1, UINT64_C(8), 2), 0x6766d875f991dbbf);
    start = now_ns();
    measure("probe-half", 128, start, probes(8, 4, UINT64_C(8), 0), 0xf529a96be566a8a0);
    start = now_ns();
    measure("probe-cluster", 128, start, probes(8, 7, UINT64_C(8), 3), 0xd9e8868dfebeb2e);
    start = now_ns();
    measure("probe-full", 128, start, probes(8, 8, UINT64_C(8), 0), 0x1dcefd3688f4da40);
    start = now_ns();
    measure("probe-holes", 128, start, probes(8, 8, UINT64_C(8), 7), 0xe347bd80f4fdbb5);
    start = now_ns();
    measure("probe-pairs", 128, start, probes(32, 32, UINT64_C(2), 1), 0x334d5734e76d1d79);
    start = now_ns();
    measure("probe-bands", 128, start, probes(32, 31, UINT64_C(4), 3), 0x5fcd91c695182d3f);
    start = now_ns();
    measure("probe-adjacent", 128, start, probes(64, 63, UINT64_C(1), 1), 0x56afc66d56edbff3);
    start = now_ns();
    measure("probe-chains", 128, start, probes(64, 64, UINT64_C(64), 7), 0xf71876a419f866eb);
    start = now_ns();
    measure("probe-wide", 128, start, probes(64, 64, UINT64_C(4294967296), 3), 0xbe8b209677402a1f);
    start = now_ns();
    measure("probe-reverse", 128, start, probes(64, 64, UINT64_C(18446744073709551615), 13), 0x33361188bc283f42);
    start = now_ns();
    measure("probe-zero", 128, start, probes(64, 64, UINT64_C(18446744073709551553), 1), 0x5db485c3e2163023);
}
