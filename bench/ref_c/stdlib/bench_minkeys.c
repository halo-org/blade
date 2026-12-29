#define _POSIX_C_SOURCE 200809L
#include "minkeys.h"
#include "../timer.h"

static uint64_t minkeys(unsigned n, unsigned radix) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = minkeys_sample(h, i, n, radix);
    return h;
}

void bench_minkeys(void) {
    uint64_t start;
    start = now_ns();
    measure("cycle-9-radix-2", 64, start, minkeys(9, 2), 0x87c457d98aeb880b);
    start = now_ns();
    measure("cycle-9-radix-5", 64, start, minkeys(9, 5), 0x8012dd8763688c85);
    start = now_ns();
    measure("cycle-9-radix-17", 64, start, minkeys(9, 17), 0xa3d360c47a9a2f3b);
    start = now_ns();
    measure("cycle-9-radix-256", 64, start, minkeys(9, 256), 0x9998328c1de5a5fb);
    start = now_ns();
    measure("cycle-17-radix-2", 64, start, minkeys(17, 2), 0x54de7dc32f0df69f);
    start = now_ns();
    measure("cycle-17-radix-5", 64, start, minkeys(17, 5), 0x2c83a98e7b5a3aa4);
    start = now_ns();
    measure("cycle-17-radix-17", 64, start, minkeys(17, 17), 0x4813653794917257);
    start = now_ns();
    measure("cycle-17-radix-256", 64, start, minkeys(17, 256), 0xfd937daaa691b9e2);
    start = now_ns();
    measure("cycle-32-radix-2", 64, start, minkeys(32, 2), 0x28eb3c45dd35d367);
    start = now_ns();
    measure("cycle-32-radix-5", 64, start, minkeys(32, 5), 0x0285033fe219d64b);
    start = now_ns();
    measure("cycle-32-radix-17", 64, start, minkeys(32, 17), 0x217e697dba2792fe);
    start = now_ns();
    measure("cycle-32-radix-256", 64, start, minkeys(32, 256), 0x8255a7af9ef0ad55);
    start = now_ns();
    measure("cycle-63-radix-2", 64, start, minkeys(63, 2), 0x7b1e261f05f78583);
    start = now_ns();
    measure("cycle-63-radix-5", 64, start, minkeys(63, 5), 0xce737576713bb994);
    start = now_ns();
    measure("cycle-63-radix-17", 64, start, minkeys(63, 17), 0xb0f6f216c24677e2);
    start = now_ns();
    measure("cycle-63-radix-256", 64, start, minkeys(63, 256), 0xb778899d3387560c);
}
