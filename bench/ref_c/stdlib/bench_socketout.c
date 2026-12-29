#define _POSIX_C_SOURCE 200809L
#include "socketout.h"
#include "../timer.h"

enum socket_case { server, client, header_split, mask_resume, opcodes, controls,
                   close_code, close_range, close_text, scalars, busy,
                   continuation, after_close };

static uint64_t socketout(enum socket_case op) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 2048; ++i) {
        struct socket_sender s = {0};
        s.server = op == server || (op == close_code && i%2);
        uint8_t data[140], out[148];
        memset(out, 0xcc, sizeof out);
        for (size_t j = 0; j < sizeof data; ++j) data[j] = 'a'+(i+j)%26;
        uint32_t key = i%5 ? UINT32_C(0x12345678)+i : 0;
        unsigned kind = 2;
        int final = 1;
        size_t n = i%141, cap = sizeof out;
        switch (op) {
        case header_split: n = 130; cap = i%9; break;
        case mask_resume: n = 121; cap = 6+i%122; break;
        case opcodes: kind = i%16; n = 7; break;
        case controls: kind = 9+i%2; final = i%3 != 0; n = 123+i%5; break;
        case close_code: case close_range: case close_text: {
            kind = 8;
            unsigned code = 1000;
            if (op == close_code) code = 995+i%21;
            if (op == close_range) code = (i%2 ? 2997 : 4997)+(i/2)%7;
            data[0] = code>>8; data[1] = code;
            n = 5;
            if (op == close_text) {
                data[2] = i%3 == 0 ? 0xed : 0xe2;
                data[3] = 0xa0; data[4] = 0x80;
                if (i%3 == 1) --n;
            }
            break;
        }
        case scalars:
            kind = 1; n = 8;
            data[4] = 0xf0+i%6; data[5] = 0x80+i%64;
            data[6] = 0x80; data[7] = 0x81;
            break;
        case busy: cap = 1+i%4; break;
        case continuation:
            check(queue_socket(&s, 2, 0, data, 3, key), "binary fragment");
            check(flush_socket(&s, out, sizeof out) == 9, "send fragment");
            kind = i%3 == 0 ? 2 : 0;
            break;
        case after_close:
            check(queue_socket(&s, 8, 1, NULL, 0, key), "close frame");
            check(flush_socket(&s, out, sizeof out) == 6, "send close");
            break;
        default: break;
        }
        int ok = queue_socket(&s, kind, final, data, n, key);
        size_t first = ok ? flush_socket(&s, out, cap) : 0;
        int blocked = op == busy && !queue_socket(&s, 9, 1, NULL, 0, key);
        h = fold(fold(fold(h, ok), first), blocked);
        h = fold(fold(h, s.pending), s.written);
        size_t last = ok ? flush_socket(&s, out+first, sizeof out-first) : 0;
        h = fold(fold(h, last), s.pending);
        for (size_t j = 0; j < sizeof out; ++j) h = fold(h, out[j]);
    }
    return h;
}

void bench_socketout(void) {
    uint64_t start;
    start = now_ns();
    measure("socket-server", 2048, start, socketout(server), 0x82a5fc4a68235ba8);
    start = now_ns();
    measure("socket-client", 2048, start, socketout(client), 0x58e5be86d3cd57b1);
    start = now_ns();
    measure("socket-short-header", 2048, start, socketout(header_split), 0x56a533d8b54d5849);
    start = now_ns();
    measure("socket-mask-resume", 2048, start, socketout(mask_resume), 0x5539bfc458acb48b);
    start = now_ns();
    measure("socket-opcodes", 2048, start, socketout(opcodes), 0x4b9d419a2a9d5100);
    start = now_ns();
    measure("socket-control-limit", 2048, start, socketout(controls), 0x1fa7b90afaad4f27);
    start = now_ns();
    measure("socket-close-code", 2048, start, socketout(close_code), 0x4599fce8bb9d8595);
    start = now_ns();
    measure("socket-close-range", 2048, start, socketout(close_range), 0xf22207bdbd2b75f6);
    start = now_ns();
    measure("socket-close-text", 2048, start, socketout(close_text), 0xdb04581270b33c75);
    start = now_ns();
    measure("socket-text-scalar", 2048, start, socketout(scalars), 0x189973b7aee81c5b);
    start = now_ns();
    measure("socket-busy", 2048, start, socketout(busy), 0x39e89e83a5b32497);
    start = now_ns();
    measure("socket-continuation", 2048, start, socketout(continuation), 0xbdfc805c454ba2d1);
    start = now_ns();
    measure("socket-after-close", 2048, start, socketout(after_close), 0xf01e820da524f81);
}
