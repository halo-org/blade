#define _POSIX_C_SOURCE 200809L
#include "sequences.h"
#include "../timer.h"

enum operation { count, find, quantify, extrema, polynomial, indexed, selective, map, filter };

static uint64_t prefixes(enum operation op) {
    uint32_t data[256], out[256];
    for (unsigned j = 0; j < 256; ++j) data[j] = (53*j + 13) % 64;
    uint64_t h = 1;
    for (size_t i = 0; i < 4096; ++i) {
        size_t n = 37*i % 257;
        uint32_t key = i % 68;
        switch (op) {
        case count: h = fold(h, seq_count(data, n, key)); break;
        case find:
            h = fold(h, seq_find(data, n, key, 0));
            h = fold(h, seq_find(data, n, key, 1));
            break;
        case quantify:
            h = fold(h, seq_any(data, n, key));
            h = fold(h, seq_all(data, n, key));
            break;
        case extrema:
            h = fold(h, seq_extreme(data, n, key, 0));
            h = fold(h, seq_extreme(data, n, key, 1));
            break;
        case polynomial: h = fold(h, seq_fold(data, n, i)); break;
        case indexed: h = fold(h, seq_indexed(data, n, i)); break;
        case selective: h = fold(h, seq_select(data, n, i, key)); break;
        case map:
        case filter: {
            size_t used = op == map ? seq_map(data, n, out, key) : seq_filter(data, n, out, key);
            check(used <= n, "sequence output");
            h = fold(h, used);
            for (size_t j = 0; j < used; ++j) h = fold(h, out[j]);
            break;
        }
        }
    }
    return h;
}

static uint64_t monotone(void) {
    uint32_t data[256];
    for (unsigned j = 0; j < 256; ++j) data[j] = j;
    uint64_t h = 1;
    for (size_t i = 0; i < 4096; ++i) {
        size_t pos = i%256;
        data[pos] = i%3 ? 0 : pos;
        int ordered = seq_sorted(data, 256);
        check(ordered == (pos < 2 || !(i%3)), "monotone prefix");
        h = fold(h, ordered);
        data[pos] = pos;
    }
    return h;
}

static uint64_t descending(void) {
    uint32_t data[1024];
    for (unsigned j = 0; j < 1024; ++j) data[j] = 512 - 2*(j/4);
    uint64_t h = 1;
    for (size_t i = 0; i < 32768; ++i) {
        uint32_t key = 131*i % 517;
        size_t rank = seq_rank(data, 1024, key);
        check(rank == (key >= 512 ? 0 : 4*(256-key/2)), "descending rank");
        h = fold(h, rank);
    }
    return h;
}

void bench_sequences(void) {
    uint64_t start;
    start = now_ns();
    measure("seq-count", 4096, start, prefixes(count), 0x215f334648d28be1);
    start = now_ns();
    measure("seq-first-last", 4096, start, prefixes(find), 0xdf2f284a6cef531f);
    start = now_ns();
    measure("seq-any-all", 4096, start, prefixes(quantify), 0x35f2a78655f0a508);
    start = now_ns();
    measure("seq-extrema", 4096, start, prefixes(extrema), 0xeeb5b60222997b06);
    start = now_ns();
    measure("seq-polynomial", 4096, start, prefixes(polynomial), 0xe28ca3087ce2c3e0);
    start = now_ns();
    measure("seq-indexed", 4096, start, prefixes(indexed), 0xdc76c24152a14cf3);
    start = now_ns();
    measure("seq-fold-filter", 4096, start, prefixes(selective), 0xf2638d6032c0f25a);
    start = now_ns();
    measure("seq-map-into", 4096, start, prefixes(map), 0xce9214d2157d2f8d);
    start = now_ns();
    measure("seq-filter-into", 4096, start, prefixes(filter), 0xdb0575c757669898);
    start = now_ns();
    measure("seq-order-check", 4096, start, monotone(), 0x5b5929e019bf2ae0);
    start = now_ns();
    measure("seq-descending-rank", 32768, start, descending(), 0x2c86dd92fa5c00c5);
}
