#define _POSIX_C_SOURCE 200809L
#include "hostdata.h"
#include "../timer.h"

static uint64_t paths(unsigned width, unsigned stride) {
    uint8_t data[4097];
    memset(data, 'x', sizeof data);
    uint64_t h = 1;
    for (unsigned i = 0; i < 2048; ++i) {
        unsigned n = width ? width + i%5 : i%17;
        unsigned pos = stride ? (i*stride) % (n+1) : n;
        data[pos] = 0;
        h = fold(h, host_path(data, n) ? n+1 : 0);
        data[pos] = 'x';
    }
    return h;
}

static uint64_t copies(int arg, unsigned base, unsigned room) {
    uint8_t data[4097], dst[4098];
    for (unsigned j = 0; j < sizeof data; ++j) data[j] = j*37;
    uint64_t h = 1;
    for (unsigned i = 0; i < 1024; ++i) {
        size_t n = base + i%9;
        dst[0] = dst[n] = 165;
        size_t used = host_copy(data, n, dst, room+i%5, arg);
        h = fold(fold(fold(h, used), dst[0]), dst[n]);
        if (used != SIZE_MAX && used) h = fold(h, dst[used-1]);
    }
    return h;
}

static uint64_t logs(unsigned width, unsigned level, int change) {
    uint8_t tag[13], out[32];
    uint64_t h = 1;
    for (unsigned i = 0; i < 4096; ++i) {
        size_t n = width ? width : i%14;
        memset(tag, 'a', sizeof tag);
        if (change) tag[i%13] = i;
        size_t used = host_record(level < 4 ? level : i%5, tag, n,
                                  UINT64_MAX - UINT64_C(0x100010001)*i, out);
        h = fold(h, used);
        for (size_t j = 0; j < used; ++j) h = fold(h, out[j]);
    }
    return h;
}

void bench_hostdata(void) {
    uint64_t start;
    start = now_ns();
    measure("host-path-small", 2048, start, paths(0, 0), 0xd2a9fcbae5277788);
    start = now_ns();
    measure("host-path-small-nul", 2048, start, paths(0, 7), 0x26f6108228ee80b);
    start = now_ns();
    measure("host-path-block", 2048, start, paths(256, 0), 0x204a8b7d39d4d81c);
    start = now_ns();
    measure("host-path-limit", 2048, start, paths(4092, 0), 0xa65237daf6c2571);
    start = now_ns();
    measure("host-path-nul", 2048, start, paths(4091, 4093), 0x4e98c8b14f882001);
    start = now_ns();
    measure("host-prefix", 1024, start, copies(0, 0, 0), 0x9a8d951e0115a0a9);
    start = now_ns();
    measure("host-prefix-cut", 1024, start, copies(0, 125, 126), 0x4843a247180ef471);
    start = now_ns();
    measure("host-prefix-cap", 1024, start, copies(0, 4089, 4094), 0xf912cab3255eaf01);
    start = now_ns();
    measure("host-argument", 1024, start, copies(1, 0, 2), 0x7a70e2447c2a2548);
    start = now_ns();
    measure("host-argument-cap", 1024, start, copies(1, 4089, 4093), 0xac1de0b9f53968aa);
    start = now_ns();
    measure("host-log-debug", 4096, start, logs(1, 0, 0), 0xc9e3dececfd65811);
    start = now_ns();
    measure("host-log-width", 4096, start, logs(0, 1, 0), 0x3cc901d7fb875c04);
    start = now_ns();
    measure("host-log-octets", 4096, start, logs(12, 2, 1), 0x8d0cdf300299cc17);
    start = now_ns();
    measure("host-log-error", 4096, start, logs(7, 3, 0), 0x44f181a856f7efa1);
    start = now_ns();
    measure("host-log-levels", 4096, start, logs(0, 4, 1), 0xf1e034831a80ed56);
}
