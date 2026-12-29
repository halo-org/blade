#define _POSIX_C_SOURCE 200809L
#include "fields.h"
#include "../timer.h"

enum action { sizes, dense, column, row_end, short_out, control, round_trip };
enum example { quoted, crlf, resume, open_quote, bare_quote, empty };

static uint64_t absorb(uint64_t h, const uint8_t *p, size_t n) {
    for (size_t i = 0; i < n; ++i) h = fold(h, p[i]);
    return h;
}

static uint64_t encode(enum action op) {
    uint8_t data[64], out[132], back[64];
    for (unsigned j = 0; j < 64; ++j)
        data[j] = op == dense || j%5 == 0 ? 34 : j%7 == 0 ? 10 : 32 + j;
    uint64_t h = 1;
    for (size_t i = 0; i < 2048; ++i) {
        size_t n = 37*i % 65;
        int last = op == row_end || (op != column && i%2);
        if (op == sizes || op == dense) {
            h = fold(h, field_size(data, n, last));
            continue;
        }
        size_t cap = sizeof out;
        if (op == short_out) cap = field_size(data, n, last)-1;
        if (op == control) {
            n = 64;
            data[i%64] = i%2 ? 127 : 0;
        }
        out[0] = 213;
        size_t used = put_field(out, cap, data, n, last);
        h = fold(h, used);
        if (op == short_out || op == control) {
            check(!used && out[0] == 213, "CSV refused write");
            h = fold(fold(h, cap), out[0]);
        } else if (op == round_trip) {
            struct csv_in r = {0};
            struct field f = next_field(&r, out, used, back, sizeof back, 1);
            check(f.consumed == used && f.written == n && f.kind == (last ? 3u : 2u), "CSV decode");
            h = absorb(h, back, n);
        } else h = absorb(h, out, used);
        if (op == control) data[i%64] = 'a';
    }
    return h;
}

static uint64_t decode(enum example op) {
    uint8_t data[24], out[24];
    memset(data, 'b', 22);
    data[22] = 13;
    data[23] = 10;
    if (op == quoted || op == resume || op == open_quote) {
        data[0] = data[6] = data[7] = data[12] = data[13] = 34;
        data[4] = ',';
        if (op != open_quote) data[21] = 34;
    }
    if (op == empty) memset(data, ',', 5);
    uint64_t h = 1;
    for (size_t i = 0; i < 4096; ++i) {
        if (op == bare_quote) data[1+i%21] = 34;
        struct csv_in r = {0};
        size_t start = 0;
        for (int j = 0; j < (op == empty ? 8 : 3); ++j) {
            size_t cap = !j && op == resume ? i%21 : 24;
            size_t end = !j && op != resume ? i%25 : 24;
            struct field f = next_field(&r, data+start, end-start, out, cap, j != 0);
            h = fold(fold(fold(h, f.kind), f.consumed), f.written);
            h = absorb(h, out, f.written);
            start += f.consumed;
        }
        if (op == bare_quote) data[1+i%21] = 'b';
    }
    return h;
}

void bench_fields(void) {
    uint64_t start;
    start = now_ns();
    measure("csv-field-size", 2048, start, encode(sizes), 0x1e0a30eb8edeed55);
    start = now_ns();
    measure("csv-dense-quotes", 2048, start, encode(dense), 0xa4736c3c42ab3469);
    start = now_ns();
    measure("csv-field-write", 2048, start, encode(column), 0x931e78dbb335c385);
    start = now_ns();
    measure("csv-row-write", 2048, start, encode(row_end), 0x2e9ea8bf376f3397);
    start = now_ns();
    measure("csv-short-write", 2048, start, encode(short_out), 0x98586e7a69e74341);
    start = now_ns();
    measure("csv-control-byte", 2048, start, encode(control), 0xd199cacdf5728801);
    start = now_ns();
    measure("csv-round-trip", 2048, start, encode(round_trip), 0x49723eef687d3fb9);
    start = now_ns();
    measure("csv-split-quote", 4096, start, decode(quoted), 0x5359caa087e84373);
    start = now_ns();
    measure("csv-split-crlf", 4096, start, decode(crlf), 0x9fc56125b94aba55);
    start = now_ns();
    measure("csv-read-resume", 4096, start, decode(resume), 0x6c84336972959e80);
    start = now_ns();
    measure("csv-open-quote", 4096, start, decode(open_quote), 0x92550b77c9aedc69);
    start = now_ns();
    measure("csv-bare-quote", 4096, start, decode(bare_quote), 0x2a9e7f82f54d4cb5);
    start = now_ns();
    measure("csv-empty-fields", 4096, start, decode(empty), 0xa9f818a38e58f0c1);
}
