#define _POSIX_C_SOURCE 200809L
#include "drains.h"
#include "../timer.h"

static uint64_t drains(unsigned x, unsigned y) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i) h = drain_bytes(h, i, x, y);
    return h;
}

void bench_drains(void) {
    uint64_t start;
    start = now_ns();
    measure("drain-1-take-1", 128, start, drains(1, 1), 0x12777afc47fe68fd);
    start = now_ns();
    measure("drain-1-take-5", 128, start, drains(1, 5), 0x73801b0e895219d5);
    start = now_ns();
    measure("drain-1-take-16", 128, start, drains(1, 16), 0x171cfd16367ce391);
    start = now_ns();
    measure("drain-1-take-65", 128, start, drains(1, 65), 0xd5b1afaae35c2e7d);
    start = now_ns();
    measure("drain-17-take-1", 128, start, drains(17, 1), 0xbc2284bdfd40dca1);
    start = now_ns();
    measure("drain-17-take-5", 128, start, drains(17, 5), 0x80d536c91c32d5ae);
    start = now_ns();
    measure("drain-17-take-16", 128, start, drains(17, 16), 0xdf32b8c3253f5fc7);
    start = now_ns();
    measure("drain-17-take-65", 128, start, drains(17, 65), 0x4a2510b14a38ae00);
    start = now_ns();
    measure("drain-64-take-1", 128, start, drains(64, 1), 0x951bc789000dcb9e);
    start = now_ns();
    measure("drain-64-take-5", 128, start, drains(64, 5), 0xbd12777612e2865a);
    start = now_ns();
    measure("drain-64-take-16", 128, start, drains(64, 16), 0x548e98b88b86b5f2);
    start = now_ns();
    measure("drain-64-take-65", 128, start, drains(64, 65), 0x262f7248e8a877a5);
    start = now_ns();
    measure("drain-127-take-1", 128, start, drains(127, 1), 0x88c0c66ba088e091);
    start = now_ns();
    measure("drain-127-take-5", 128, start, drains(127, 5), 0x4221d69dc5298a87);
    start = now_ns();
    measure("drain-127-take-16", 128, start, drains(127, 16), 0x4321bb2b7daff36a);
    start = now_ns();
    measure("drain-127-take-65", 128, start, drains(127, 65), 0x61cc6a52193e185d);
}
