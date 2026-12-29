#define _POSIX_C_SOURCE 200809L
#include "addresses.h"
#include "../timer.h"

enum addresses_case { absolute, relative, empty, ipv6, tail, future, overflow,
                      duplicate, bad_escape, scheme, fragment, query, canonical };

static uint64_t observe(uint64_t h, const uint8_t *s, struct part p) {
    h = fold(fold(fold(h, p.present), p.start), p.size);
    for (size_t i = 0; i < p.size; ++i) h = fold(h, s[p.start+i]);
    return h;
}

static uint64_t values(uint64_t h, const uint8_t *s, size_t n) {
    size_t pos = 0;
    for (unsigned j = 0; j < 4; ++j) {
        struct item field = next_query(s, n, pos);
        h = observe(h, s, field.key);
        uint8_t out[32] = {0};
        size_t size = uri_unescape(s+field.value.start, field.value.size, out, sizeof out);
        h = fold(fold(h, field.value.present), size);
        for (size_t k = 0; k < sizeof out; ++k) h = fold(h, out[k]);
        pos = field.next;
        h = fold(h, pos);
    }
    return h;
}

static uint64_t addresses(enum addresses_case op) {
    static const char *const fixtures[] = {
        "https://us%65r:p%40ss@EXAMPLE.net:443/a/../b?q=one%20two#f",
        "../one/a:b?arg=a?b&=tail#p/q", "//@:?#", "tcp://[2001:db8::1]:65535/p",
        "//[::ffff:192.0.2.25]:0/", "//[vAf.a:b!]/", "x://host:65536/x",
        "//a@b@c/path", "//ab%2G.net/", "1+bad:name", "s+2.-:opaque#frag?x/#bad",
        "//example/?x=a%2Fb&empty=&bare&p=%00%FF", "//x/a/%2E/b/../%7e?k=%2F"
    };
    const char *src = fixtures[op];
    const uint8_t *s = (const uint8_t *)src;
    size_t len = strlen(src);
    uint64_t h = 1;
    for (unsigned i = 0; i < 1024; ++i) {
        struct address_parts a;
        size_t n = i%(len+1);
        int ok = split_address(src, n, &a);
        h = fold(fold(h, ok ? n : 0), ok);
        if (!ok) continue;
        h = observe(h, s, a.scheme);
        h = observe(h, s, a.authority);
        h = observe(h, s, a.user);
        h = observe(h, s, a.host);
        h = observe(h, s, a.port);
        h = observe(h, s, a.path);
        h = observe(h, s, a.query);
        h = observe(h, s, a.fragment);
        h = fold(h, a.number);
        if (op == query) h = values(h, s+a.query.start, a.query.size);
        if (op == canonical) {
            uint8_t out[32] = {0};
            size_t size = clean_path(s+a.path.start, a.path.size, out, sizeof out, 1);
            h = fold(h, size);
            for (size_t j = 0; j < sizeof out; ++j) h = fold(h, out[j]);
        }
    }
    return h;
}

void bench_addresses(void) {
    uint64_t start;
    start = now_ns();
    measure("uri-absolute", 1024, start, addresses(absolute), 0x5e70f6ff2444af36);
    start = now_ns();
    measure("uri-relative", 1024, start, addresses(relative), 0xd043b9926f81ba59);
    start = now_ns();
    measure("uri-empty-parts", 1024, start, addresses(empty), 0xa542d3796a684874);
    start = now_ns();
    measure("uri-ipv6", 1024, start, addresses(ipv6), 0x98369057e14c2221);
    start = now_ns();
    measure("uri-ipv4-tail", 1024, start, addresses(tail), 0x431630c034846cc8);
    start = now_ns();
    measure("uri-future", 1024, start, addresses(future), 0xe94cb5cbf654caac);
    start = now_ns();
    measure("uri-port-overflow", 1024, start, addresses(overflow), 0x2adae1a6f5f7b398);
    start = now_ns();
    measure("uri-double-user", 1024, start, addresses(duplicate), 0xba6b62b6a6fbfaa0);
    start = now_ns();
    measure("uri-host-escape", 1024, start, addresses(bad_escape), 0x3c0197911d870dd0);
    start = now_ns();
    measure("uri-scheme", 1024, start, addresses(scheme), 0x188b444e9e259288);
    start = now_ns();
    measure("uri-fragment", 1024, start, addresses(fragment), 0xb59ba21d62abf4f1);
    start = now_ns();
    measure("uri-query-values", 1024, start, addresses(query), 0x15e77a2174dece1f);
    start = now_ns();
    measure("uri-canonical", 1024, start, addresses(canonical), 0x81507cecd3972109);
}
