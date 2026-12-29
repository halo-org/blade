#define _POSIX_C_SOURCE 200809L
#include "subnets.h"
#include "../timer.h"

enum test_kind { ipv4, high, low, parent, invalid, short4, full6, ties, bad,
                 dual, zero, ladder, replace };

static uint64_t digest(uint64_t h, struct address a) {
    return fold(fold(fold(fold(h, a.family), a.bits), a.hi), a.lo);
}

static uint64_t containment(enum test_kind op) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 8192; ++i) {
        struct address a = {0x20010db8abcdefff, 0x123456789abcdef0, 6, i%129};
        if (op == ipv4 || op == invalid) a = (struct address){0, 0xc0000201, 4, i%33};
        struct address b = a;
        b.bits = b.family == 4 ? 32 : 128;
        if (op == high) b.hi ^= UINT64_C(1) << (i%64);
        if (op == low || op == ipv4) b.lo ^= UINT64_C(1) << (i%(op == low ? 64 : 32));
        if (op == parent) b.bits = 73*i%129;
        if (op == invalid) {
            if (i%5 == 0) b.hi = 1;
            if (i%5 == 1) a.lo += UINT64_C(1)<<32;
            if (i%5 == 2) b.bits = 33;
            if (i%5 == 3) b.family = 6;
        }
        h = fold(fold(h, covers(a, b)), covers(b, a));
    }
    return h;
}

static uint64_t spelling(enum test_kind op) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 2048; ++i) {
        struct address a = {0x20010db8abcdef12, UINT64_MAX-i, 6, i%129};
        if (op == short4) a = (struct address){0, 0xffffffffu - 7919*i, 4, i%33};
        if (op == ties) a = (struct address){0x2001000000001234, 0x4567000000001000+i, 6, 128};
        if (op == bad) a.bits = 128 + i%3;
        uint8_t text[44];
        memset(text, 0x5a, sizeof text);
        size_t cap = op == short4 ? i%20 : op == full6 ? i%44 : sizeof text;
        size_t n = print_network(a, text, cap);
        h = fold(h, n);
        for (size_t j = 0; j < sizeof text; ++j) h = fold(h, text[j]);
        if (n) {
            struct address parsed;
            check(n < sizeof text, "prefix output");
            text[n] = 0;
            check(parse_network((const char *)text, &parsed), "prefix round trip");
            h = digest(h, parsed);
        }
    }
    return h;
}

static uint64_t policies(enum test_kind op) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 512; ++i) {
        struct policy p = {.capacity = op == replace ? i%9 : 16};
        for (unsigned j = 0; j < 16; ++j) {
            struct address a = {0, 0xc0000200u+j, 4, 2*j};
            if (op == ladder) a = (struct address){0x20010db800000000, j, 6, 8*j};
            if (op == dual) a = (struct address){0, j, 4+2*(j%2), j/2};
            if (op == replace) a.bits = j%8 + 20;
            h = fold(h, install(&p, a, op == zero && j%2 ? 0 : i*16+j+1));
        }
        h = fold(h, p.count);
        for (unsigned j = 0; j < 16; ++j) {
            struct address a = {0, 0xc0000200u ^ (1u << ((i+j)%32)), 4, 32};
            if (op == ladder) a = (struct address){0x20010db800000000, UINT64_C(1)<<((i+j)%64), 6, 128};
            if (op == dual) a = (struct address){0, j, 4+2*(j%2), (i+j)%10};
            struct route r = resolve(&p, a);
            h = fold(digest(h, r.network), r.value);
        }
    }
    return h;
}

void bench_subnets(void) {
    uint64_t start;
    start = now_ns();
    measure("subnet-ipv4", 8192, start, containment(ipv4), 0x4278293ba1174591);
    start = now_ns();
    measure("subnet-high", 8192, start, containment(high), 0x34a4627b74cc3f01);
    start = now_ns();
    measure("subnet-low", 8192, start, containment(low), 0xdbbebec115f8c181);
    start = now_ns();
    measure("subnet-parent", 8192, start, containment(parent), 0x8c60ed3932e76a62);
    start = now_ns();
    measure("subnet-invalid", 8192, start, containment(invalid), 0x12a40039a9bfb592);
    start = now_ns();
    measure("subnet-short4", 2048, start, spelling(short4), 0x3fb730b44b2bd271);
    start = now_ns();
    measure("subnet-full6", 2048, start, spelling(full6), 0x6191c9e2097e449c);
    start = now_ns();
    measure("subnet-ties", 2048, start, spelling(ties), 0x4eeb8c451f726c51);
    start = now_ns();
    measure("subnet-bad", 2048, start, spelling(bad), 0xc34ee133bfaaa40e);
    start = now_ns();
    measure("subnet-dual", 512, start, policies(dual), 0x8cb29c1a451a99df);
    start = now_ns();
    measure("subnet-zero", 512, start, policies(zero), 0x714e092936517bc1);
    start = now_ns();
    measure("subnet-ladder", 512, start, policies(ladder), 0x219a3245fd72c401);
    start = now_ns();
    measure("subnet-replace", 512, start, policies(replace), 0x27f39c008d63dc3b);
}
