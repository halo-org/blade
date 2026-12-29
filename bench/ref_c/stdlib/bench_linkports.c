#define _POSIX_C_SOURCE 200809L
#include "linkports.h"
#include "../timer.h"

static uint64_t linkports(uint64_t x, uint64_t y) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i) h = linkports_sample(h, i, x, y);
    return h;
}

void bench_linkports(void) {
    uint64_t start;
    start = now_ns();
    measure("href-1-port-0", 128, start, linkports(1, 0), 0xcc603ef95edf3e61);
    start = now_ns();
    measure("href-1-port-1", 128, start, linkports(1, 1), 0x5829668a059e4fdb);
    start = now_ns();
    measure("href-1-port-65535", 128, start, linkports(1, 65535), 0x5b1de5977adef723);
    start = now_ns();
    measure("href-1-port-65536", 128, start, linkports(1, 65536), 0xca12116c17a89cb1);
    start = now_ns();
    measure("href-8-port-0", 128, start, linkports(8, 0), 0x76bf497e04c49941);
    start = now_ns();
    measure("href-8-port-1", 128, start, linkports(8, 1), 0x3870fe455f50deae);
    start = now_ns();
    measure("href-8-port-65535", 128, start, linkports(8, 65535), 0xce0733eedb261fa2);
    start = now_ns();
    measure("href-8-port-65536", 128, start, linkports(8, 65536), 0x0e8ebc411ef8b881);
    start = now_ns();
    measure("href-62-port-0", 128, start, linkports(62, 0), 0xb09de8ff90535951);
    start = now_ns();
    measure("href-62-port-1", 128, start, linkports(62, 1), 0x41eea1ad3e652be4);
    start = now_ns();
    measure("href-62-port-65535", 128, start, linkports(62, 65535), 0x396bc7f8e1c79fa0);
    start = now_ns();
    measure("href-62-port-65536", 128, start, linkports(62, 65536), 0x011f5d38a2183721);
    start = now_ns();
    measure("href-63-port-0", 128, start, linkports(63, 0), 0xea653a5fa0060ee1);
    start = now_ns();
    measure("href-63-port-1", 128, start, linkports(63, 1), 0xb95b7ef65d6c3211);
    start = now_ns();
    measure("href-63-port-65535", 128, start, linkports(63, 65535), 0xa672e6fb950f8f01);
    start = now_ns();
    measure("href-63-port-65536", 128, start, linkports(63, 65536), 0x2de5234ea9be9061);
}
