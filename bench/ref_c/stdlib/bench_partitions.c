#define _POSIX_C_SOURCE 200809L
#include "partitions.h"
#include "../timer.h"

static uint64_t partitions(size_t n, unsigned step, unsigned radix, unsigned mask) {
    uint64_t keys[96], h = 1;
    for (unsigned i = 0; i < 128; ++i) {
        for (size_t j = 0; j < n; ++j) keys[j] = (i + step*j)%radix;
        h = selected_keys(h, keys, n, mask, (i*37)%(radix+1));
    }
    return h;
}

void bench_partitions(void) {
    uint64_t start;
    start = now_ns();
    measure("select-single", 128, start, partitions(1, 1, 256, 0), 0x8a7c09b3cae7acb8);
    start = now_ns();
    measure("select-pair", 128, start, partitions(2, 3, 128, 1), 0xf7231120b3d6d21);
    start = now_ns();
    measure("select-small", 128, start, partitions(15, 9, 32, 0), 0x282ee394e02de4f8);
    start = now_ns();
    measure("select-cutoff", 128, start, partitions(16, 5, 128, 0), 0xcdb8b56a136db5d7);
    start = now_ns();
    measure("select-beyond", 128, start, partitions(17, 5, 128, 0), 0xc40bfd8b063ee90);
    start = now_ns();
    measure("select-flat", 128, start, partitions(32, 0, 64, 0), 0x819767323564af2d);
    start = now_ns();
    measure("select-binary", 128, start, partitions(33, 1, 2, 0), 0x562c65ffe77550aa);
    start = now_ns();
    measure("select-cyclic", 128, start, partitions(64, 7, 16, 0), 0x3bc43e6831582e5e);
    start = now_ns();
    measure("select-ascending", 128, start, partitions(96, 1, 256, 0), 0x7da35669f1fa8ff);
    start = now_ns();
    measure("select-reverse", 128, start, partitions(96, 255, 256, 0), 0xf05d897100b28332);
    start = now_ns();
    measure("select-even", 128, start, partitions(96, 53, 256, 1), 0xc132a67216357ad2);
    start = now_ns();
    measure("select-sparse", 128, start, partitions(96, 21, 256, 15), 0x922e776d3031687);
    start = now_ns();
    measure("select-misses", 128, start, partitions(96, 65, 256, 255), 0xf4af90450a443741);
    start = now_ns();
    measure("select-clusters", 128, start, partitions(96, 27, 37, 2), 0x45c7b1f0007b607);
    start = now_ns();
    measure("select-stripes", 128, start, partitions(96, 31, 97, 9), 0x1c31f9f5f3816a35);
    start = now_ns();
    measure("select-bands", 128, start, partitions(96, 79, 256, 48), 0x2afc700b7c8a018b);
}
