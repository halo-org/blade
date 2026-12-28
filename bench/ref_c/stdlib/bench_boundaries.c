#define _POSIX_C_SOURCE 200809L
#include "wire.h"
#include "streams.h"
#include "../timer.h"
#include <arpa/inet.h>

static const uint8_t names[33] = {
    [12] = 3, 'c','o','m',0, 7,'e','x','a','m','p','l','e',192,12, 3,'w','w','w',192,17
};

static uint64_t compressed(void) {
    uint64_t h = 1;
    uint8_t name[255];
    for (size_t i = 0; i < 16384; ++i) {
        size_t size, n = dns_expand(names, sizeof names, 27, name, &size);
        check(n == 6 && size == 17, "expanded DNS name");
        h = fold(h, n + name[i % size]);
    }
    return h;
}

static uint64_t question(void) {
    uint64_t h = 1;
    uint8_t wire[21] = {0}, name[255];
    size_t size;
    check(dns_expand(names, sizeof names, 27, name, &size) == 6, "question name");
    for (size_t i = 0; i < 16384; ++i) {
        size_t n = dns_question(name, size, i+1, wire, 20 + (i & 1));
        check(n == 21*(i & 1), "question capacity");
        h = fold(h, n + wire[i % 21]);
    }
    return h;
}

static uint64_t chunked(void) {
    uint8_t wire[384], data[256];
    uint64_t h = 1;
    for (size_t i = 0; i < 256; ++i) data[i] = i*17;
    for (size_t i = 0; i < 4096; ++i) {
        size_t n = http_write(wire, sizeof wire, 1, 1, data, i % 257);
        check(n > 0, "HTTP chunk");
        h = fold(h, n + wire[i*19 % n]);
    }
    return h;
}

static uint64_t large_data(void) {
    uint8_t wire[16393], data[16384] = {0};
    uint64_t h = 1;
    check(h2_write(wire, sizeof wire, 0, 0, NULL, 0) == 33, "H2 settings");
    for (unsigned i = 0; i < 256; ++i) {
        data[16383] = i;
        size_t n = h2_write(wire, sizeof wire, INT32_MAX - 2*i, 0, data, sizeof data);
        check(n == sizeof wire, "H2 maximum DATA");
        h = fold(h, wire[16392] + 256*wire[i % 9]);
    }
    return h;
}

static uint64_t length_switch(void) {
    uint8_t wire[134], data[126];
    uint64_t h = 1;
    for (unsigned i = 0; i < sizeof data; ++i) data[i] = i*43;
    for (unsigned i = 0; i < 8192; ++i) {
        size_t len = 125 + (i & 1), split = i % 9;
        uint32_t key = 0x12345678 + i;
        size_t n = ws_write(wire, split, 0, 0, key, data, len);
        check(n == split, "WS header split");
        n += ws_write(wire + split, sizeof wire - split, split, 0, key, data, len);
        check(n == 131 + 3*(i & 1), "WS extended length");
        h = fold(h, n + wire[i*17 % n]);
    }
    return h;
}

static uint64_t ipv6(void) {
    uint64_t h = 1;
    char buf[48];
    struct in6_addr addr;
    for (unsigned i = 0; i < 8192; ++i) {
        const char *s = i & 1 ? "fd00:abcd:1234:1::" : "2001:db8:0:0:1:0:0:3";
        check(inet_pton(AF_INET6, s, &addr) == 1, "IPv6 parse");
        check(inet_ntop(AF_INET6, &addr, buf, sizeof buf) != NULL, "IPv6 format");
        size_t n = strlen(buf);
        check(n > 0, "empty IPv6");
        h = fold(h, n + buf[i % n]);
    }
    return h;
}

static uint64_t escapes(void) {
    uint64_t h = 1;
    uint8_t buf[48];
    for (unsigned i = 0; i < 8192; ++i) {
        size_t n = decode_uri("q%3dA%2fb%2BC%20%f0%9f%8C%8D%00", buf, sizeof buf);
        check(n > 0 && n < sizeof buf, "URI escape");
        h = fold(h, n + buf[i % n]);
        check(decode_uri("%41%4", buf, sizeof buf) == SIZE_MAX && buf[0] == 'q', "short escape");
    }
    return h;
}

static uint64_t quoting(void) {
    uint64_t h = 1;
    uint8_t wire[140], data[64];
    for (size_t i = 0; i < sizeof data; ++i) data[i] = i % 3 ? '"' : ',';
    for (size_t i = 0; i < 8192; ++i) {
        size_t n = csv_quote(data, i % 65, i & 1, wire, sizeof wire);
        check(n > 0, "CSV quote");
        h = fold(h, n + wire[i*29 % n]);
    }
    return h;
}

static uint64_t replies(void) {
    uint64_t h = 1;
    uint8_t wire[64];
    for (int i = 0; i < 4096; ++i) {
        size_t n = resp_array(i - 2048, wire, sizeof wire);
        check(n > 0, "RESP array");
        h = fold(h, n + wire[i*13 % n]);
    }
    return h;
}

static uint64_t incomplete(void) {
    uint8_t buf[256];
    uint64_t h = 1;
    for (unsigned i = 0; i < sizeof buf; i += 4) memcpy(buf + i, "\xf0\x9f\x8c\x8d", 4);
    for (unsigned i = 0; i < 4096; ++i) {
        size_t n = i % 257, count = scalar_count(buf, n);
        check((count == SIZE_MAX) == (n % 4 != 0), "UTF-8 truncation");
        h = fold(h, count == SIZE_MAX ? 257 : count);
    }
    return h;
}

static uint64_t integers(void) {
    static const uint64_t args[] = {23,24,255,256,65535,65536,UINT32_MAX,UINT64_C(1)<<32,UINT64_MAX};
    uint64_t h = 1;
    uint8_t wire[9];
    for (unsigned i = 0; i < 8192; ++i) {
        size_t n = cbor_integer(i & 1, args[i % 9], wire, sizeof wire);
        check(n > 0, "CBOR integer");
        h = fold(h, n + wire[i % n]);
    }
    return h;
}

static uint64_t nested(void) {
    static const uint8_t wire[] = "((((((((((((((((leaf))))))))))))))))";
    uint64_t h = 1;
    for (unsigned i = 0; i < 2048; ++i)
        check(sexpr_events(wire, sizeof wire - 1, &h) == 33, "S-expression depth");
    return h;
}

static uint64_t fragments(void) {
    uint64_t h = 1;
    struct echo_frame f = {0};
    uint8_t wire[64] = {63};
    for (unsigned i = 0; i < 1024; ++i) {
        wire[63] = i;
        for (size_t j = 0; j < 64; ++j) check(frame_input(&f, wire + j, 1) == 1, "byte input");
        check(frame_ack(&f, 63) && f.ready, "partial ack");
        h = fold(h, f.have + f.data[63]);
        check(frame_ack(&f, 1) && !f.ready, "final ack");
    }
    return h;
}

void bench_boundaries(void) {
    uint64_t start = now_ns();
    measure("dns-compressed", 16384, start, compressed(), 0x2a11e0332721c83e);
    start = now_ns();
    measure("dns-question", 16384, start, question(), 0x14aa02edf1f81dd0);
    start = now_ns();
    measure("http-chunk-width", 4096, start, chunked(), 0xa02c78584de1b082);
    start = now_ns();
    measure("h2-max-data", 256, start, large_data(), 0xf4ce8c92d442a901);
    start = now_ns();
    measure("ws-length-switch", 8192, start, length_switch(), 0xb932eb625009fd57);
    start = now_ns();
    measure("ipv6-compress", 8192, start, ipv6(), 0x44d99dd225ff80d1);
    start = now_ns();
    measure("uri-escapes", 8192, start, escapes(), 0x33c68b8188bc2f0f);
    start = now_ns();
    measure("csv-quoted", 8192, start, quoting(), 0x468ee20a8ac49abe);
    start = now_ns();
    measure("resp-array", 4096, start, replies(), 0x562a1f8a58114b24);
    start = now_ns();
    measure("utf8-cut", 4096, start, incomplete(), 0xff1a46082c491385);
    start = now_ns();
    measure("cbor-widths", 8192, start, integers(), 0xa93cee0591b2826e);
    start = now_ns();
    measure("sexpr-depth", 2048, start, nested(), 0xe4515512a3ba0001);
    start = now_ns();
    measure("frame-bytewise", 1024, start, fragments(), 0x1652f8bcced0c01);
}
