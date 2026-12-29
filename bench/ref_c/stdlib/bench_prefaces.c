#define _POSIX_C_SOURCE 200809L
#include "prefaces.h"
#include "../timer.h"

static uint64_t prefaces(int client, unsigned tag, unsigned base, unsigned flags,
                         size_t size, unsigned stream) {
    uint8_t wire[45] = "PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n";
    wire[26] = size;
    wire[27] = 4;
    wire[28] = flags;
    wire[32] = stream;
    wire[33] = tag >> 8;
    wire[34] = tag;
    wire[40] = 3;
    size_t offset = client ? 0 : 24, n = 33 + size - offset;
    uint64_t h = 1;
    for (unsigned i = 0; i < 2048; ++i) {
        wire[29] = (i & 1) << 7;
        unsigned value = base + i%4;
        for (unsigned j = 0; j < 4; ++j) wire[38-j] = value >> (8*j);
        wire[43] = i >> 8;
        wire[44] = i;
        h = settings_trace(h, wire+offset, n, client, i%(n+1), i/(n+1)%13);
    }
    return h;
}

void bench_prefaces(void) {
    uint64_t start;
    start = now_ns();
    measure("preface-empty", 2048, start, prefaces(1, 0, 0, 0, 0, 0), 0x132d3a8df063a5a5);
    start = now_ns();
    measure("preface-table", 2048, start, prefaces(1, 1, 4094, 0, 6, 0), 0x1bb1e7c1478a99f5);
    start = now_ns();
    measure("preface-push-client", 2048, start, prefaces(1, 2, 0, 0, 12, 0), 0x534bd8b0b67acad7);
    start = now_ns();
    measure("preface-push-server", 2048, start, prefaces(0, 2, 0, 0, 12, 0), 0x5b844c85febc760b);
    start = now_ns();
    measure("preface-concurrency", 2048, start,
            prefaces(0, 3, 0xfffffffc, 0, 6, 0), 0x2864655549474bd1);
    start = now_ns();
    measure("preface-window", 2048, start, prefaces(1, 4, 2147483646, 0, 12, 0), 0x7ec9b18ee960e9c7);
    start = now_ns();
    measure("preface-frame-min", 2048, start, prefaces(1, 5, 16382, 0, 12, 0), 0x961d4f5efdcdbae9);
    start = now_ns();
    measure("preface-frame-max", 2048, start, prefaces(0, 5, 16777214, 0, 6, 0), 0x79f08505c1a0a3d9);
    start = now_ns();
    measure("preface-header-list", 2048, start, prefaces(0, 6, 65534, 0, 12, 0), 0xddf25ce90c227f7d);
    start = now_ns();
    measure("preface-unknown", 2048, start,
            prefaces(1, 65535, 0xfffffffc, 0, 12, 0), 0x1e92f479bf4781bc);
    start = now_ns();
    measure("preface-ack-empty", 2048, start, prefaces(0, 0, 0, 1, 0, 0), 0xb3b915d6ffee5605);
    start = now_ns();
    measure("preface-ack-body", 2048, start, prefaces(1, 3, 1, 1, 6, 0), 0xcf39168456ba17b2);
    start = now_ns();
    measure("preface-partial-setting", 2048, start, prefaces(1, 2, 0, 0, 11, 0), 0x26af2953d9c93b8f);
    start = now_ns();
    measure("preface-nonzero-stream", 2048, start, prefaces(0, 4, 0, 0, 6, 1), 0x91051a2e64634681);
    start = now_ns();
    measure("preface-reserved-flag", 2048, start, prefaces(1, 3, 0, 128, 12, 0), 0xcb228d0f98ef6e69);
    start = now_ns();
    measure("preface-repeated", 2048, start, prefaces(0, 3, 17, 0, 12, 0), 0x2b6ff9120d877569);
}
