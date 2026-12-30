#define _POSIX_C_SOURCE 200809L
#include "cutnodes.h"
#include "../timer.h"

static uint64_t cutnodes(unsigned n, unsigned density) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = cutnodes_sample(h, i, n, density);
    return h;
}

void bench_cutnodes(void) {
    uint64_t start;
    start = now_ns();
    measure("cutnodes-3-density-1", 64, start, cutnodes(3, 1), 0x8f197b72c19b806f);
    start = now_ns();
    measure("cutnodes-3-density-3", 64, start, cutnodes(3, 3), 0xdfbf5aceb81b40b0);
    start = now_ns();
    measure("cutnodes-3-density-6", 64, start, cutnodes(3, 6), 0x11f9a1178d371322);
    start = now_ns();
    measure("cutnodes-3-density-12", 64, start, cutnodes(3, 12), 0x4d72ed647a568303);
    start = now_ns();
    measure("cutnodes-5-density-1", 64, start, cutnodes(5, 1), 0x845df20ecc435df5);
    start = now_ns();
    measure("cutnodes-5-density-3", 64, start, cutnodes(5, 3), 0x1111782469cc2823);
    start = now_ns();
    measure("cutnodes-5-density-6", 64, start, cutnodes(5, 6), 0xa2cc117d58494db0);
    start = now_ns();
    measure("cutnodes-5-density-12", 64, start, cutnodes(5, 12), 0x81f478dd532df826);
    start = now_ns();
    measure("cutnodes-8-density-1", 64, start, cutnodes(8, 1), 0x2c5ca1794796c24d);
    start = now_ns();
    measure("cutnodes-8-density-3", 64, start, cutnodes(8, 3), 0xa6a82b15e3de5bda);
    start = now_ns();
    measure("cutnodes-8-density-6", 64, start, cutnodes(8, 6), 0xe898b973a901a1df);
    start = now_ns();
    measure("cutnodes-8-density-12", 64, start, cutnodes(8, 12), 0x0a485216c233e8d0);
    start = now_ns();
    measure("cutnodes-11-density-1", 64, start, cutnodes(11, 1), 0x8e81890b69ffeaf1);
    start = now_ns();
    measure("cutnodes-11-density-3", 64, start, cutnodes(11, 3), 0x1b11a3f88ac7cba1);
    start = now_ns();
    measure("cutnodes-11-density-6", 64, start, cutnodes(11, 6), 0xc18f5fb2a845004d);
    start = now_ns();
    measure("cutnodes-11-density-12", 64, start, cutnodes(11, 12), 0x826652d6aebb59d0);
}
