#define _POSIX_C_SOURCE 200809L
#include "branches.h"
#include "../timer.h"

enum branches_case { ascending, parity, outside, first_split, holes, refill, drain_min,
                     drain_max, overflow, scan, extremes, gaps, replace };

static uint64_t observe(uint64_t h, const struct ordered_item *e) {
    h = fold(h, e != NULL);
    return fold(fold(h, e ? e->key : 0), e ? e->value : 0);
}

static uint64_t branches(enum branches_case op) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i) {
        struct ordered a = {0};
        unsigned n = op == first_split ? 14+i%4 : 128;
        for (unsigned j = 0; j < n; ++j) {
            uint64_t k = j;
            if (op == parity) k = 2*(j%64)+j/64;
            if (op == outside) k = j%2 ? 127-j/2 : j/2;
            uint64_t key = k*4;
            if (op == extremes && j%2) key = UINT64_MAX-(key-4);
            h = fold(h, ordered_put(&a, key, i+j));
            h = observe(h, ordered_edge(&a, j%2));
        }
        if (op == drain_min || op == drain_max) {
            while (a.size) {
                uint64_t key = ordered_edge(&a, op == drain_max)->key;
                h = fold(h, ordered_drop(&a, key));
                h = observe(h, ordered_edge(&a, op == drain_max));
            }
        }
        for (unsigned j = 0; j < 32; ++j) {
            uint64_t key = ((i+29*j)%128)*4;
            if (op == holes || op == refill || op == scan) {
                h = fold(h, ordered_drop(&a, key));
                h = observe(h, ordered_bound(&a, key));
                if (op == refill) h = fold(h, ordered_put(&a, key+1, j));
                if (op == holes) h = fold(h, ordered_drop(&a, key));
            }
            if (op == overflow) h = fold(h, ordered_put(&a, key+2, j));
            if (op == gaps) h = observe(h, ordered_bound(&a, key+1));
            if (op == replace) h = fold(h, ordered_put(&a, 32*(j%16), UINT64_MAX-i-j));
        }
        h = fold(h, a.size);
        h = observe(h, ordered_edge(&a, 0));
        h = observe(h, ordered_edge(&a, 1));
        uint64_t keys[128], values[128];
        size_t count = ordered_scan(&a, op == scan ? i*2 : 0, op == scan ? i*2+131 : UINT64_MAX,
                                    keys, values);
        h = fold(h, count);
        for (size_t j = 0; j < count; ++j) h = fold(fold(h, keys[j]), values[j]);
    }
    return h;
}

void bench_branches(void) {
    uint64_t start;
    start = now_ns();
    measure("btree-ascending", 128, start, branches(ascending), 0x250e8b0077687281);
    start = now_ns();
    measure("btree-parity", 128, start, branches(parity), 0xc6cd6cead6afeb81);
    start = now_ns();
    measure("btree-outside-in", 128, start, branches(outside), 0xb42efb8b2ac6ae81);
    start = now_ns();
    measure("btree-first-split", 128, start, branches(first_split), 0xa028dd3a36805a81);
    start = now_ns();
    measure("btree-holes", 128, start, branches(holes), 0x45844d33cac8ad);
    start = now_ns();
    measure("btree-refill", 128, start, branches(refill), 0x3036c3dbbcc073f5);
    start = now_ns();
    measure("btree-drain-min", 128, start, branches(drain_min), 0xcbc0dec1cd462501);
    start = now_ns();
    measure("btree-drain-max", 128, start, branches(drain_max), 0xe7707db1b7cdca81);
    start = now_ns();
    measure("btree-overflow", 128, start, branches(overflow), 0xe2063eeb544cdd81);
    start = now_ns();
    measure("btree-scan-after-delete", 128, start, branches(scan), 0xf3c560145419ba1b);
    start = now_ns();
    measure("btree-extremes", 128, start, branches(extremes), 0xaf75b033935f6a01);
    start = now_ns();
    measure("btree-gap-search", 128, start, branches(gaps), 0x3f5b89c9a56356ad);
    start = now_ns();
    measure("btree-separators", 128, start, branches(replace), 0xd7ab9d576a2ad201);
}
