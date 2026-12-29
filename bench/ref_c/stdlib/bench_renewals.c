#define _POSIX_C_SOURCE 200809L
#include "renewals.h"
#include "../timer.h"

static uint64_t renewals(unsigned period, unsigned replaced) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i) h = renewals_sample(h, i, period, replaced);
    return h;
}

void bench_renewals(void) {
    uint64_t start;
    start = now_ns();
    measure("renew-1-of-64-mod-1", 128, start, renewals(1, 1), 0x21037948a9a5c301);
    start = now_ns();
    measure("renew-1-of-64-mod-7", 128, start, renewals(7, 1), 0xf7d3005b2569e0dc);
    start = now_ns();
    measure("renew-1-of-64-mod-32", 128, start, renewals(32, 1), 0xd172d0e71ac60001);
    start = now_ns();
    measure("renew-1-of-64-mod-53", 128, start, renewals(53, 1), 0xdd92af8a782576c9);
    start = now_ns();
    measure("renew-15-of-64-mod-1", 128, start, renewals(1, 15), 0xce2216b5d5722ac1);
    start = now_ns();
    measure("renew-15-of-64-mod-7", 128, start, renewals(7, 15), 0xd0fc52062b6f47fa);
    start = now_ns();
    measure("renew-15-of-64-mod-32", 128, start, renewals(32, 15), 0x43d0c5c14e533371);
    start = now_ns();
    measure("renew-15-of-64-mod-53", 128, start, renewals(53, 15), 0x6644afd42a0dfe3d);
    start = now_ns();
    measure("renew-32-of-64-mod-1", 128, start, renewals(1, 32), 0x4d179b22364b6c01);
    start = now_ns();
    measure("renew-32-of-64-mod-7", 128, start, renewals(7, 32), 0x9e5cf6183d9afc6b);
    start = now_ns();
    measure("renew-32-of-64-mod-32", 128, start, renewals(32, 32), 0x46254bf1fba7f401);
    start = now_ns();
    measure("renew-32-of-64-mod-53", 128, start, renewals(53, 32), 0xbfc085d343533488);
    start = now_ns();
    measure("renew-64-of-64-mod-1", 128, start, renewals(1, 64), 0x483d1f6c169b0001);
    start = now_ns();
    measure("renew-64-of-64-mod-7", 128, start, renewals(7, 64), 0xd1faf879954b9274);
    start = now_ns();
    measure("renew-64-of-64-mod-32", 128, start, renewals(32, 64), 0x9cfb518671521001);
    start = now_ns();
    measure("renew-64-of-64-mod-53", 128, start, renewals(53, 64), 0xaf7a7e844ac28d2);
}
