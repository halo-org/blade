#define _POSIX_C_SOURCE 200809L
#include "paths.h"
#include "../timer.h"

enum query_op { prefix, offset, decode };
enum action { encode, room, decode_room, cuts, digit, round_trip };
enum path_op { dots, escaped, empty, capacity };

static uint64_t output(uint64_t h, const uint8_t *out, size_t n) {
    h = fold(h, n);
    if (n == SIZE_MAX) return fold(h, out[0]);
    for (size_t i = 0; i < n; ++i) h = fold(h, out[i]);
    return h;
}

static uint64_t queries(enum query_op op) {
    static const uint8_t text[] = "k0=x%20y&&bare&blank=&=42&x=a=b&%41=v+%3D";
    uint8_t out[64];
    uint64_t h = 1;
    for (size_t i = 0; i < 2048; ++i) {
        size_t n = op == prefix ? i % sizeof text : sizeof text - 1;
        size_t pos = op == offset ? i % (n+3) : op == decode ? i % 4 : 0;
        for (size_t j = 0; j < 8; ++j) {
            struct item item = next_query(text, n, pos);
            struct part parts[] = {item.key, item.value};
            for (size_t k = 0; k < 2; ++k) {
                struct part part = parts[k];
                h = fold(fold(h, part.present), part.start);
                const uint8_t *src = text + part.start;
                if (op == decode) {
                    size_t len = uri_unescape(src, part.size, out, sizeof out);
                    check(len != SIZE_MAX, "query decode");
                    h = output(h, out, len);
                } else h = output(h, src, part.size);
            }
            pos = item.next;
            h = fold(h, pos);
        }
    }
    return h;
}

static uint64_t octets(enum action op) {
    static const uint8_t coded[] = "%00a%fFz+1=%2f&%7e";
    uint8_t raw[64], out[192], back[64], pair[] = "%41%7f";
    for (unsigned j = 0; j < 64; ++j) raw[j] = 71*j + 3;
    uint64_t h = 1;
    for (size_t i = 0; i < 2048; ++i) {
        size_t n = 37*i % 65, used;
        raw[0] = i;
        out[0] = 213;
        if (op == digit) {
            pair[4] = i / 256 % 2 ? i : '7';
            pair[5] = i / 256 % 2 ? 'f' : i;
            used = uri_unescape(pair, 6, out, sizeof out);
        } else if (op == cuts || op == decode_room) {
            size_t limit = op == cuts ? i % sizeof coded : sizeof coded - 1;
            used = uri_unescape(coded, limit, out, op == cuts ? sizeof out : i%16);
        } else {
            used = uri_escape(raw, n, out, op == room ? i%160 : sizeof out);
        }
        h = output(h, out, used);
        if (op == round_trip) {
            check(used <= sizeof out && uri_unescape(out, used, back, sizeof back) == n, "URI round trip");
            h = output(h, back, n);
        }
    }
    return h;
}

static uint64_t paths(enum path_op op) {
    const char *fixture = op == escaped ? "/a/%7e/./%41/%2E%2e/t/%62" :
                          op == empty ? "/one/./two//three/../end" : "/a/b/./c/../d/e/../f/./g";
    size_t len = strlen(fixture);
    uint8_t out[64];
    uint64_t h = 1;
    for (size_t i = 0; i < 2048; ++i) {
        size_t n = op == capacity ? len : i%(len+1);
        out[0] = 213;
        size_t used = clean_path((const uint8_t *)fixture, n, out, op == capacity ? i%16 : 64, op != dots);
        h = output(h, out, used);
    }
    return h;
}

void bench_paths(void) {
    uint64_t start;
    start = now_ns();
    measure("query-prefixes", 2048, start, queries(prefix), 0xb9941c1fed8f6f13);
    start = now_ns();
    measure("query-offsets", 2048, start, queries(offset), 0x2ba4624a7ba0084a);
    start = now_ns();
    measure("query-decoded", 2048, start, queries(decode), 0x52f73c34cdf77401);
    start = now_ns();
    measure("percent-encode", 2048, start, octets(encode), 0x9ec81d1359fd8b4c);
    start = now_ns();
    measure("percent-encode-room", 2048, start, octets(room), 0x4a0edca831b9a9af);
    start = now_ns();
    measure("percent-decode-room", 2048, start, octets(decode_room), 0x74d149d898883201);
    start = now_ns();
    measure("percent-prefixes", 2048, start, octets(cuts), 0x614f8c1fbdcb4e6a);
    start = now_ns();
    measure("percent-digits", 2048, start, octets(digit), 0x184af2440565de29);
    start = now_ns();
    measure("percent-round-trip", 2048, start, octets(round_trip), 0xc646bf3546eed602);
    start = now_ns();
    measure("path-dot-segments", 2048, start, paths(dots), 0xf6c0c40d5acd65a3);
    start = now_ns();
    measure("path-unreserved", 2048, start, paths(escaped), 0x67ac0f34b7ad2607);
    start = now_ns();
    measure("path-empty-segment", 2048, start, paths(empty), 0x7faae23491b8989b);
    start = now_ns();
    measure("path-capacity", 2048, start, paths(capacity), 0x1e2c81364be50101);
}
