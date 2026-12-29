#define _POSIX_C_SOURCE 200809L
#include "ports.h"
#include "../timer.h"

static uint64_t packet(uint64_t h, struct sender *s, unsigned kind, unsigned id,
                       unsigned value, const uint8_t *payload, size_t room) {
    uint8_t out[67];
    memset(out, 165, sizeof out);
    size_t n = kind == 2 ? value : 0;
    enum send_status status = send_packet(s, kind, id, value, payload, n, out, room);
    h = fold(fold(h, status), status == sent_ok ? 3+n : 0);
    for (unsigned j = 0; j < sizeof out; ++j) h = fold(h, out[j]);
    return h;
}

static uint64_t ports(unsigned id, unsigned chunk, unsigned stop) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 512; ++i) {
        struct sender s = {.parity=id%2};
        uint8_t payload[64];
        for (unsigned j = 0; j < 64; ++j) payload[j] = (i+j)%256;
        h = packet(h, &s, 1, id, 0, payload, 3);
        h = packet(h, &s, 1, id, 0, payload, 3);
        h = packet(h, &s, 2, id, chunk, payload, i%(chunk+3));
        for (unsigned j = 0; j < 5; ++j) {
            payload[0] = j;
            h = packet(h, &s, 2, id, chunk, payload, 67);
        }
        h = packet(h, &s, 6, 0, i%256, payload, 3);
        h = packet(h, &s, stop, id, 0, payload, i%3);
        h = packet(h, &s, stop, id, 0, payload, 3);
        h = packet(h, &s, 2, id, 1, payload, 67);
        h = packet(h, &s, 7, 0, i%256, payload, 3);
    }
    return h;
}

void bench_ports(void) {
    uint64_t start;
    start = now_ns();
    measure("port-minimum", 512, start, ports(1, 1, 4), 0x959e95c7499b9a01);
    start = now_ns();
    measure("port-even", 512, start, ports(2, 8, 4), 0x185cb44c8b1d6c01);
    start = now_ns();
    measure("port-max-id", 512, start, ports(16, 12, 4), 0x61aefa28f80bc601);
    start = now_ns();
    measure("port-short", 512, start, ports(15, 13, 4), 0xccff9e0115aba401);
    start = now_ns();
    measure("port-quarter", 512, start, ports(1, 16, 4), 0xf7d7572abcce2c01);
    start = now_ns();
    measure("port-residual", 512, start, ports(1, 21, 4), 0x8e2e76d5baedb401);
    start = now_ns();
    measure("port-blocked", 512, start, ports(1, 22, 4), 0x852e64f74351b801);
    start = now_ns();
    measure("port-half", 512, start, ports(1, 32, 4), 0x742f6f52241df801);
    start = now_ns();
    measure("port-over-half", 512, start, ports(1, 33, 4), 0x3df3a3d7a2f67a01);
    start = now_ns();
    measure("port-left-one", 512, start, ports(1, 63, 4), 0x287c355bf3dc7e01);
    start = now_ns();
    measure("port-exhaust", 512, start, ports(1, 64, 4), 0x46f97c0bf4d9001);
    start = now_ns();
    measure("port-reset", 512, start, ports(1, 1, 5), 0xed5b47af86286401);
    start = now_ns();
    measure("port-even-reset", 512, start, ports(16, 32, 5), 0x8244d419da919001);
    start = now_ns();
    measure("port-full-reset", 512, start, ports(15, 64, 5), 0xed68aec050dd8801);
}
