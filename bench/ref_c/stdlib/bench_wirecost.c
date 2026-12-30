#define _POSIX_C_SOURCE 200809L
#include "wirecost.h"
#include "../timer.h"

static uint64_t wirecost(unsigned n, unsigned span) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = wirecost_sample(h, i, n, span);
    return h;
}

void bench_wirecost(void) {
    uint64_t start;
    start = now_ns();
    measure("wirecost-4-span-2", 64, start, wirecost(4, 2), 0x32c28dead6752732);
    start = now_ns();
    measure("wirecost-4-span-5", 64, start, wirecost(4, 5), 0xbf3f6fec5911a01e);
    start = now_ns();
    measure("wirecost-4-span-13", 64, start, wirecost(4, 13), 0xd21e804c998d234f);
    start = now_ns();
    measure("wirecost-4-span-32", 64, start, wirecost(4, 32), 0xd7bd12af1904ee26);
    start = now_ns();
    measure("wirecost-7-span-2", 64, start, wirecost(7, 2), 0xc65665e6c859d25a);
    start = now_ns();
    measure("wirecost-7-span-5", 64, start, wirecost(7, 5), 0xf51ad19ea173e157);
    start = now_ns();
    measure("wirecost-7-span-13", 64, start, wirecost(7, 13), 0x7c205f654aa9f83c);
    start = now_ns();
    measure("wirecost-7-span-32", 64, start, wirecost(7, 32), 0x93fcdd8597563984);
    start = now_ns();
    measure("wirecost-12-span-2", 64, start, wirecost(12, 2), 0xd3b7ef5ab59a0674);
    start = now_ns();
    measure("wirecost-12-span-5", 64, start, wirecost(12, 5), 0x879a67409f805ef7);
    start = now_ns();
    measure("wirecost-12-span-13", 64, start, wirecost(12, 13), 0x16fb67374bf99ef5);
    start = now_ns();
    measure("wirecost-12-span-32", 64, start, wirecost(12, 32), 0x74998e60edcd8010);
    start = now_ns();
    measure("wirecost-16-span-2", 64, start, wirecost(16, 2), 0xae513f040d0fa940);
    start = now_ns();
    measure("wirecost-16-span-5", 64, start, wirecost(16, 5), 0x6903eadf3dbec117);
    start = now_ns();
    measure("wirecost-16-span-13", 64, start, wirecost(16, 13), 0x2e72925c01331ae0);
    start = now_ns();
    measure("wirecost-16-span-32", 64, start, wirecost(16, 32), 0x7a92768b8ee51488);
}
