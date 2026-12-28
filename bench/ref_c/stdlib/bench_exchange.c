#define _POSIX_C_SOURCE 200809L
#include "exchange.h"
#include "../timer.h"

static uint64_t absorb(uint64_t h, const uint8_t *s, size_t n) {
    for (size_t i = 0; i < n; ++i) h = fold(h, s[i]);
    return h;
}

static uint64_t requests(const uint8_t *input, size_t n, size_t count, int bad) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 2048; ++i)
        check(request_batch(input, n, count, &h) == !bad, "HTTP batch");
    return h;
}

static uint64_t settings(void) {
    uint8_t wire[21], params[12] = {[1] = 4, [7] = 5, [10] = 64};
    uint64_t h = 1;
    for (unsigned i = 0; i < 8192; ++i) {
        struct writer tx = {0};
        params[2] = 127 + (i&1);
        params[11] = i;
        size_t n = h2_control(&tx, wire, 4, 0, 0, params, sizeof params, 0, 0);
        check(n == (i&1 ? 0u : 21u), "H2 initial window size");
        h = absorb(fold(h, tx.status), wire, n);
    }
    return h;
}

static void open_writer(struct writer *tx) {
    uint8_t wire[9];
    check(h2_control(tx, wire, 4, 0, 0, NULL, 0, 0, 0) == 9, "H2 initial SETTINGS");
}

static uint64_t continuation(void) {
    struct writer tx = {0};
    uint8_t wire[16];
    static const uint8_t text[] = "abcdefg";
    uint64_t h = 1;
    open_writer(&tx);
    for (unsigned i = 0; i < 4096; ++i) {
        unsigned id = 2*i + 1;
        check(h2_control(&tx, wire, 1, 0, id, text, 2, 0, 0) == 11, "HEADERS");
        h = absorb(h, wire, 11);
        check(!h2_control(&tx, wire, 9, 4, id+2, text+2, 2, 0, 0), "wrong stream");
        check(h2_control(&tx, wire, 9, 4, id, text+4, 3, 0, 0) == 12, "CONTINUATION");
        h = absorb(h, wire, 12);
    }
    return h;
}

static uint64_t credit(void) {
    struct writer tx = {0};
    uint8_t wire[13], delta[4] = {0};
    uint64_t h = 1;
    open_writer(&tx);
    for (unsigned i = 0; i < 8192; ++i) {
        unsigned id = (i >> 2)&1;
        delta[3] = i%4;
        size_t n = h2_control(&tx, wire, 8, 0, id, delta, 4, INT32_MAX-2, INT32_MAX-1);
        check(n == (delta[3] && delta[3] <= 2-id ? 13u : 0u), "WINDOW_UPDATE");
        h = absorb(fold(h, tx.status), wire, n);
    }
    return h;
}

static uint64_t fragments(void) {
    static const uint8_t euro[] = {226, 130, 172}, ping[] = {'?'};
    uint8_t wire[10];
    struct fragment tx = {0};
    uint64_t h = 1;
    for (unsigned i = 0; i < 4096; ++i) {
        size_t split = 1 + (i&1);
        size_t first = ws_frame(&tx, wire, 1, 0, 0x12340000 + i, euro, split);
        check(first == 6 + split, "text fragment");
        h = absorb(h, wire, first);
        check(ws_frame(&tx, wire, 9, 1, 0x23450000 + i, ping, 1) == 7, "ping");
        h = absorb(h, wire, 7);
        size_t last = ws_frame(&tx, wire, 0, 1, 0x34560000 + i, euro+split, 3-split);
        check(last == 9 - split, "final text fragment");
        h = absorb(h, wire, last);
    }
    return h;
}

static uint64_t control(void) {
    struct fragment tx = {0};
    uint8_t wire[127], msg[126] = {0};
    uint64_t h = 1;
    for (unsigned i = 0; i < 4096; ++i) {
        msg[124] = i;
        check(!ws_frame(&tx, wire, 9, 1, 0, msg, 126), "oversize ping");
        check(!ws_frame(&tx, wire, 10, 0, 0, msg, 0), "fragmented pong");
        check(ws_frame(&tx, wire, 9 + (i&1), 1, 0, msg, 125) == sizeof wire, "control limit");
        h = absorb(h, wire, sizeof wire);
    }
    return h;
}

static uint64_t masking(void) {
    uint8_t data[257] = {0};
    uint64_t h = 1;
    for (unsigned i = 0; i < 4096; ++i) {
        size_t split = i%258;
        uint32_t key = 0xa1b20000 + i;
        ws_mask(data, split, key, 0);
        ws_mask(data+split, sizeof data-split, key, split);
        h = absorb(h, data, sizeof data);
        ws_mask(data, sizeof data, key, 0);
    }
    return h;
}

void bench_exchange(void) {
    static const uint8_t chunks[] = "POST / HTTP/1.1\r\nHost: example.org\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nabc\r\na\r\n0123456789\r\n0\r\n\r\n";
    static const uint8_t trailer[] = "POST / HTTP/1.1\r\nHost: example.org\r\nTransfer-Encoding: chunked\r\n\r\n1\r\nx\r\n0\r\nX-Tag: y\r\n";
    static const uint8_t pipeline[] = "POST / HTTP/1.1\r\nHost: example.org\r\nContent-Length: 3\r\n\r\nabcGET / HTTP/1.1\r\nHost: demo\r\n\r\n";
    uint64_t start;
    start = now_ns();
    measure("http-chunks", 2048, start, requests(chunks, sizeof chunks - 1, 1, 0), 0x2f02360588df0801);
    start = now_ns();
    measure("http-trailer", 2048, start, requests(trailer, sizeof trailer - 1, 1, 1), 0xfd6e9fc1d4a08001);
    start = now_ns();
    measure("http-pipeline", 2048, start, requests(pipeline, sizeof pipeline - 1, 2, 0), 0x322f08c53b82d001);
    start = now_ns();
    measure("h2-settings", 8192, start, settings(), 0x54cb8a981f3b4001);
    start = now_ns();
    measure("h2-continuation", 4096, start, continuation(), 0x1ac2279863515401);
    start = now_ns();
    measure("h2-window-update", 8192, start, credit(), 0x1514f1afdb02a001);
    start = now_ns();
    measure("ws-fragments", 4096, start, fragments(), 0x1b18f8f92e94fe01);
    start = now_ns();
    measure("ws-control", 4096, start, control(), 0xfcd6385471931001);
    start = now_ns();
    measure("ws-mask-split", 4096, start, masking(), 0x2ed130d5cdaf3401);
}
