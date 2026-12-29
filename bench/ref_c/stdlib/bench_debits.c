#define _POSIX_C_SOURCE 200809L
#include "debits.h"
#include "../timer.h"

static uint64_t debits(uint64_t x, uint64_t y) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i) h = debits_sample(h, i, x, y);
    return h;
}

void bench_debits(void) {
    uint64_t start;
    start = now_ns();
    measure("debit-1-mode-0", 128, start, debits(1, 0), 0x83983ddf8e6cfa79);
    start = now_ns();
    measure("debit-1-mode-1", 128, start, debits(1, 1), 0xfb6ccb23a60fac09);
    start = now_ns();
    measure("debit-1-mode-2", 128, start, debits(1, 2), 0xe65bff12a8c7d6c9);
    start = now_ns();
    measure("debit-1-mode-3", 128, start, debits(1, 3), 0x21cf5a31725b2689);
    start = now_ns();
    measure("debit-2-mode-0", 128, start, debits(2, 0), 0x5ad1db98b6e3a32d);
    start = now_ns();
    measure("debit-2-mode-1", 128, start, debits(2, 1), 0x71a96245eb5f56d9);
    start = now_ns();
    measure("debit-2-mode-2", 128, start, debits(2, 2), 0x267542510d879c8d);
    start = now_ns();
    measure("debit-2-mode-3", 128, start, debits(2, 3), 0x615ad2c8567b4a45);
    start = now_ns();
    measure("debit-15-mode-0", 128, start, debits(15, 0), 0x297326c2e032a3e5);
    start = now_ns();
    measure("debit-15-mode-1", 128, start, debits(15, 1), 0x7c2135caf8ec962d);
    start = now_ns();
    measure("debit-15-mode-2", 128, start, debits(15, 2), 0x22fab7c61f87c8b5);
    start = now_ns();
    measure("debit-15-mode-3", 128, start, debits(15, 3), 0x8da384111505f2d5);
    start = now_ns();
    measure("debit-64-mode-0", 128, start, debits(64, 0), 0x7be9d577a383a8cf);
    start = now_ns();
    measure("debit-64-mode-1", 128, start, debits(64, 1), 0xd56e9fba65f235ef);
    start = now_ns();
    measure("debit-64-mode-2", 128, start, debits(64, 2), 0x1f2ce987e6e64bcf);
    start = now_ns();
    measure("debit-64-mode-3", 128, start, debits(64, 3), 0x9cc282e0d3564c1f);
}
