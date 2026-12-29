#define _POSIX_C_SOURCE 200809L
#include "names.h"
#include "../timer.h"

enum names_case { plain, chain, self_link, cycle, header, clipped, room,
                  reserved, letters, punctuation, transaction, question, flags };

static uint64_t match(uint64_t h, enum names_case op, unsigned i) {
    uint8_t q[19] = {i >> 8, i, 1, 0, 0, 1, [12]=1, 'A'+i%26, 0, 0, 28, 0, 1};
    uint8_t r[19];
    memcpy(r, q, sizeof q);
    r[2] |= 0x80;
    r[13] += 32;
    if (op == punctuation && i%2) {
        q[13] = '[';
        r[13] = '{';
    }
    if (op == transaction && i%3) r[i%2] ^= 1;
    if (op == question && i%5) r[15+i%4] ^= 1;
    if (op == flags) r[2] ^= 1u << (i%8);
    return fold(h, response_match(q, sizeof q, r, sizeof r));
}

static uint64_t names(enum names_case op) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 2048; ++i) {
        if (op >= letters) {
            h = match(h, op, i);
            continue;
        }
        uint8_t wire[25] = {[12]=3, 'c', 'o', 'm', 0, 1, 'x', 192, 12,
                           1, 'a'+i%26, 192, 17};
        if (op == plain) wire[23] = 0;
        if (op == self_link && i%2) wire[24] = 21;
        if (op == cycle && i%3) wire[20] = 21;
        if (op == header) wire[24] = i%13;
        if (op == reserved && i%4) wire[21] = i%2 ? 64 : 128;
        size_t n = op == clipped ? 21+i%5 : sizeof wire;
        uint8_t labels[255], out[12];
        memset(out, 0xa5, sizeof out);
        size_t size, used = dns_expand(wire, n, 21, labels, &size);
        size_t written = name_write(labels, size, out, op == room ? i%12 : sizeof out);
        h = fold(fold(fold(h, used), size), written);
        for (size_t j = 0; j < sizeof out; ++j) h = fold(h, out[j]);
    }
    return h;
}

void bench_names(void) {
    uint64_t start;
    start = now_ns();
    measure("dns-uncompressed", 2048, start, names(plain), 0xd110ab6362dbbdb1);
    start = now_ns();
    measure("dns-suffix-chain", 2048, start, names(chain), 0x49499e7fd653b6e1);
    start = now_ns();
    measure("dns-self-loop", 2048, start, names(self_link), 0xd4e9f070c87324b);
    start = now_ns();
    measure("dns-pointer-cycle", 2048, start, names(cycle), 0x379309a736623a62);
    start = now_ns();
    measure("dns-header-pointer", 2048, start, names(header), 0xaa18ae305debf0ba);
    start = now_ns();
    measure("dns-name-cut", 2048, start, names(clipped), 0xfccc6d8424567e13);
    start = now_ns();
    measure("dns-name-room", 2048, start, names(room), 0xac0c9f1f354027d1);
    start = now_ns();
    measure("dns-reserved-label", 2048, start, names(reserved), 0x29c8116b6227a0d9);
    start = now_ns();
    measure("dns-case-fold", 2048, start, names(letters), 0x898022f737f6e801);
    start = now_ns();
    measure("dns-punctuation", 2048, start, names(punctuation), 0x3b52850d98e07001);
    start = now_ns();
    measure("dns-transaction", 2048, start, names(transaction), 0xfcd1fc11f1ba1bc);
    start = now_ns();
    measure("dns-question-fields", 2048, start, names(question), 0x828b3d824ef45d0f);
    start = now_ns();
    measure("dns-flags", 2048, start, names(flags), 0xc72f0e803e9c2001);
}
