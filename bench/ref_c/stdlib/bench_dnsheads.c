#define _POSIX_C_SOURCE 200809L
#include "dnsheads.h"
#include "../timer.h"

static uint64_t dnsheads(unsigned n, unsigned room) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = dnsheads_sample(h, i, n, room);
    return h;
}

void bench_dnsheads(void) {
    uint64_t start;
    start = now_ns();
    measure("dnsh-11-to-11", 64, start, dnsheads(11, 11), 0xdc04c1f27cae3b41);
    start = now_ns();
    measure("dnsh-11-to-12", 64, start, dnsheads(11, 12), 0x3c6910ca316fc481);
    start = now_ns();
    measure("dnsh-11-to-65535", 64, start, dnsheads(11, 65535), 0x220bd7db09406e81);
    start = now_ns();
    measure("dnsh-11-to-65536", 64, start, dnsheads(11, 65536), 0xf6534ea73c5f5081);
    start = now_ns();
    measure("dnsh-12-to-11", 64, start, dnsheads(12, 11), 0xb8cccf4e89965d41);
    start = now_ns();
    measure("dnsh-12-to-12", 64, start, dnsheads(12, 12), 0xafe2a9b96dda3081);
    start = now_ns();
    measure("dnsh-12-to-65535", 64, start, dnsheads(12, 65535), 0xf52229a177e26f81);
    start = now_ns();
    measure("dnsh-12-to-65536", 64, start, dnsheads(12, 65536), 0xc5f5965a9f8175c1);
    start = now_ns();
    measure("dnsh-65535-to-11", 64, start, dnsheads(65535, 11), 0xe75d3a5a73f97881);
    start = now_ns();
    measure("dnsh-65535-to-12", 64, start, dnsheads(65535, 12), 0xf6d57e63ab481441);
    start = now_ns();
    measure("dnsh-65535-to-65535", 64, start, dnsheads(65535, 65535), 0x5d211f0e0b59f141);
    start = now_ns();
    measure("dnsh-65535-to-65536", 64, start, dnsheads(65535, 65536), 0x9a212c45480503c1);
    start = now_ns();
    measure("dnsh-65536-to-11", 64, start, dnsheads(65536, 11), 0x169f766fee027a81);
    start = now_ns();
    measure("dnsh-65536-to-12", 64, start, dnsheads(65536, 12), 0xe7299b181238d081);
    start = now_ns();
    measure("dnsh-65536-to-65535", 64, start, dnsheads(65536, 65535), 0x5692bbd665447101);
    start = now_ns();
    measure("dnsh-65536-to-65536", 64, start, dnsheads(65536, 65536), 0x2c18853442921d81);
}
