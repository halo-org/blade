#define _POSIX_C_SOURCE 200809L
#include "h2out.h"
#include "../timer.h"

enum frame_case { preface, connection, credit, padding, header, priority, reset,
                  promise, ping, shutdown, extension, reserved, interleave };

static uint64_t h2out(enum frame_case op) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 2048; ++i) {
        uint8_t p[24], out[64];
        for (unsigned j = 0; j < sizeof p; ++j) p[j] = i+31*j;
        struct h2_sender s = {op == preface, 0, INT32_MAX, 0};
        if (op != preface)
            check(send_frame(&s, out, sizeof out, 4, 0, 0, NULL, 0, 0, 0).bytes == 9,
                  "opening SETTINGS");
        uint32_t id = 2*i+1;
        size_t n = i%21, cap = sizeof out;
        uint8_t type = 0, flags = 0xf7;
        int link = 64, window = 64;
        switch (op) {
        case preface:
            type = 4; flags = 0; id = 0; cap = 31+i%11;
            p[0] = 0; p[1] = 3; n = i%2 ? 6 : 0;
            break;
        case connection: link = i%17; break;
        case credit: window = i%13; break;
        case padding:
            flags = 9; n = 16; p[0] = i%18;
            memset(p+8, 0, 8);
            if (i%5 == 1) p[15] = 1;
            break;
        case header:
            type = 1; flags = 0xff; p[0] = 2;
            if (n >= 3) p[n-1] = p[n-2] = 0;
            break;
        case priority: type = 2; n = 4+i%3; break;
        case reset: type = 3; n = 4; if (i%4 == 0) id = 0; break;
        case promise:
            type = 5; flags = 4; n = 12;
            p[0] = 128; p[1] = p[2] = 0; p[3] = i%17;
            break;
        case ping: type = 6; id = 0; flags = i; n = 7+i%3; break;
        case shutdown:
            type = 7; id = 0; n = 12;
            p[0] = 128; p[1] = p[2] = 0; p[3] = 32;
            check(send_frame(&s, out, sizeof out, type, 0, 0, p, n, 0, 0).bytes == 21,
                  "first GOAWAY");
            p[3] = i%48;
            break;
        case extension: type = 10+i%246; flags = i; cap = 9+i%15; break;
        case reserved: type = 1; flags = 4; id = UINT32_C(0x7ffffff0)+i%32; break;
        case interleave:
            check(send_frame(&s, out, sizeof out, 1, 0, id, p, 3, 0, 0).bytes == 12,
                  "opening HEADERS");
            type = i%2 ? 9 : 6; flags = 4; n = 8;
            if (type == 6) id = 0;
            break;
        }
        memset(out, 0xcc, sizeof out);
        struct sent_frame r = send_frame(&s, out, cap, type, flags, id, p, n, link, window);
        h = fold(fold(fold(fold(h, r.bytes), r.status), s.pending), s.last);
        for (size_t j = 0; j < sizeof out; ++j) h = fold(h, out[j]);
    }
    return h;
}

void bench_h2out(void) {
    uint64_t start;
    start = now_ns();
    measure("h2-client-preface", 2048, start, h2out(preface), 0xddccfd32db3e6fea);
    start = now_ns();
    measure("h2-data-connection", 2048, start, h2out(connection), 0xeef415468e380ea0);
    start = now_ns();
    measure("h2-data-stream", 2048, start, h2out(credit), 0x1685c8595185fad6);
    start = now_ns();
    measure("h2-data-padding", 2048, start, h2out(padding), 0xeacfc71ebca1e0cb);
    start = now_ns();
    measure("h2-header-priority", 2048, start, h2out(header), 0x61fdd63e842cb790);
    start = now_ns();
    measure("h2-priority-size", 2048, start, h2out(priority), 0xf4fab3baa04d411e);
    start = now_ns();
    measure("h2-reset-stream", 2048, start, h2out(reset), 0x370d3f816d42e081);
    start = now_ns();
    measure("h2-promise", 2048, start, h2out(promise), 0x6721e4dd7690a4f9);
    start = now_ns();
    measure("h2-ping-ack", 2048, start, h2out(ping), 0x82b22b1f8aedd31c);
    start = now_ns();
    measure("h2-goaway-order", 2048, start, h2out(shutdown), 0xeeeab8537ed7529d);
    start = now_ns();
    measure("h2-extension", 2048, start, h2out(extension), 0x5f2b8bc9258ec940);
    start = now_ns();
    measure("h2-reserved-id", 2048, start, h2out(reserved), 0xd2f0da23e55bafb5);
    start = now_ns();
    measure("h2-interleaved", 2048, start, h2out(interleave), 0xec5c304decf76e01);
}
