#define _POSIX_C_SOURCE 200809L
#include "records.h"
#include "../timer.h"

enum record_case { ipv4, ipv6, text, alias, service, bad_text, bad_alias, bad_service,
                   capacity, truncation, wrong_class, owner, empty_text };

static uint64_t records(enum record_case op) {
    uint64_t h = 1;
    uint8_t wire[51] = {0}, out[40];
    memcpy(wire+12, "\007example\0", 9);
    for (unsigned i = 0; i < 2048; ++i) {
        wire[21] = 1;
        wire[22] = 'a'+i%26;
        wire[23] = 192;
        wire[24] = op == owner ? 10+i%4 : 12;
        wire[28] = op == wrong_class ? i%4 : 1;
        for (unsigned j = 0; j < 4; ++j) wire[29+j] = i+79*j;
        uint8_t *data = wire+35;
        for (unsigned j = 0; j < 16; ++j) data[j] = i+37*j;
        unsigned kind = 1, size = 4;
        if (op == ipv6 || op == truncation || op == capacity) {
            kind = 28;
            size = 16;
        } else if (op == text || op == bad_text || op == empty_text) {
            kind = 16;
            size = 8;
            data[0] = 2;
            data[3] = op == bad_text ? 4+i%3 : 4;
            if (op == empty_text) data[3] = data[4] = data[5] = data[6] = data[7] = 0;
        } else if (op == alias || op == bad_alias) {
            kind = 5;
            size = 4;
            data[0] = 1;
            data[1] = 'Z';
            data[2] = 192;
            data[3] = op == bad_alias && i%3 ? 35 : 12;
        } else if (op == service || op == bad_service) {
            kind = 33;
            size = 9;
            data[6] = 1;
            data[7] = 's';
            data[8] = 0;
            if (op == bad_service && i%2) {
                data[6] = 192;
                data[7] = 12;
                size = 8;
            }
        }
        wire[26] = kind;
        wire[34] = size;
        size_t n = op == truncation ? 21+i%31 : 35+size;
        size_t cap = op == capacity ? 30+i%11 : sizeof out;
        memset(out, 0xcc, sizeof out);
        size_t written;
        size_t consumed = expand_record(wire, n, 21, out, cap, &written);
        h = fold(fold(h, consumed), written);
        for (unsigned j = 0; j < 40; ++j) h = fold(h, out[j]);
    }
    return h;
}

void bench_records(void) {
    uint64_t start;
    start = now_ns();
    measure("rr-ipv4", 2048, start, records(ipv4), 0xb721746808c7a469);
    start = now_ns();
    measure("rr-ipv6", 2048, start, records(ipv6), 0x46f908919c586825);
    start = now_ns();
    measure("rr-text", 2048, start, records(text), 0x5316cee7d4c87ee9);
    start = now_ns();
    measure("rr-alias", 2048, start, records(alias), 0xa14d7c9d69443d71);
    start = now_ns();
    measure("rr-service", 2048, start, records(service), 0x201ab43cc08a93b9);
    start = now_ns();
    measure("rr-bad-text", 2048, start, records(bad_text), 0x169e20f1f5241ed2);
    start = now_ns();
    measure("rr-bad-alias", 2048, start, records(bad_alias), 0xa5bcca9367cbbed0);
    start = now_ns();
    measure("rr-bad-service", 2048, start, records(bad_service), 0x691077390717373f);
    start = now_ns();
    measure("rr-capacity", 2048, start, records(capacity), 0xe4214e7b41959a81);
    start = now_ns();
    measure("rr-truncation", 2048, start, records(truncation), 0xc83f2b39574d0f52);
    start = now_ns();
    measure("rr-wrong-class", 2048, start, records(wrong_class), 0xac914f760b624335);
    start = now_ns();
    measure("rr-owner", 2048, start, records(owner), 0x8728b27f2fdfcae7);
    start = now_ns();
    measure("rr-empty-text", 2048, start, records(empty_text), 0x990d501c41300f19);
}
