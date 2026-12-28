#define _POSIX_C_SOURCE 200809L
#include "wire.h"
#include "../timer.h"

static uint64_t hops(void) {
    uint8_t packet[83] = {[12] = 1, 'a'}, name[255];
    uint64_t h = 1;
    for (unsigned j = 0; j < 17; ++j) {
        size_t pos = 15 + 4*j;
        packet[pos] = 1;
        packet[pos+1] = 'b' + j;
        packet[pos+2] = 192;
        packet[pos+3] = j ? pos-4 : 12;
    }
    for (size_t i = 0; i < 8192; ++i) {
        size_t jumps = 1 + i%17, n;
        size_t used = dns_expand(packet, sizeof packet, 11 + 4*jumps, name, &n);
        check(jumps == 17 ? !used && !n : used == 4 && n == 3 + 2*jumps, "DNS hop limit");
        h = fold(h, used);
        for (size_t j = 0; j < n; ++j) h = fold(h, name[j]);
    }
    return h;
}

static uint64_t labels(void) {
    uint8_t packet[258] = {0}, name[255];
    memset(packet, 'a', 256);
    packet[0] = packet[64] = packet[128] = 63;
    uint64_t h = 1;
    for (size_t i = 0; i < 8192; ++i) {
        size_t width = 60 + i%5, n;
        packet[192] = width;
        packet[193+width] = 0;
        size_t used = dns_expand(packet, sizeof packet, 0, name, &n);
        check(used == (width <= 61 ? width+194 : 0) && used == n, "DNS label width");
        h = fold(h, used+n);
    }
    return h;
}

static uint64_t dense(void) {
    uint8_t packet[255] = {0}, name[255];
    uint64_t h = 1;
    for (size_t i = 0; i < 127; ++i) {
        packet[2*i] = 1;
        packet[2*i+1] = 'a' + i%26;
    }
    for (size_t i = 0; i < 4096; ++i) {
        size_t n, used = dns_expand(packet, 254 + (i&1), 0, name, &n);
        check(used == 255*(i&1) && used == n, "DNS root terminator");
        h = fold(h, used+n);
    }
    return h;
}

static uint64_t nested(void) {
    uint8_t packet[34];
    uint64_t h = 1;
    for (size_t i = 0; i < 4096; ++i) {
        size_t depth = 31 + i%3;
        memset(packet, 0x81, depth);
        packet[depth] = 22;
        int valid = cbor_valid(packet, depth+1);
        check(valid == (depth <= 32), "CBOR array nesting");
        h = fold(h, 2*depth + valid);
    }
    return h;
}

static uint64_t keys(void) {
    uint8_t packet[] = {0xa2, 0x82, 0x61, 'a', 10, 0xf5, 0x82, 0x61, 'a', 0, 0xf5};
    uint64_t h = 1;
    for (size_t i = 0; i < 2048; ++i) {
        packet[9] = i%24;
        int valid = cbor_valid(packet, sizeof packet);
        check(valid == (packet[9] > 10), "CBOR array key order");
        h = fold(h, 2*packet[9] + valid);
    }
    return h;
}

static uint64_t wide(void) {
    uint8_t packet[9] = {0};
    uint64_t h = 1;
    for (unsigned i = 0; i < 2048; ++i) {
        packet[0] = i&1 ? 0x3b : 0x1b;
        packet[1] = 127*(i%3);
        packet[8] = i;
        int valid = cbor_valid(packet, sizeof packet);
        check(valid == (i%3 != 0), "CBOR minimal 64-bit argument");
        h = fold(h, valid);
        for (size_t j = 0; j < sizeof packet; ++j) h = fold(h, packet[j]);
    }
    return h;
}

static uint64_t unsupported(int tags) {
    uint8_t packet[] = {0x81, 0, tags ? 0 : 0xff};
    uint64_t h = 1;
    for (size_t i = 0; i < 2048; ++i) {
        packet[1] = tags ? 0xc0 + i%24 : 0x5f + 32*(i%4);
        check(!cbor_valid(packet, sizeof packet), "unsupported CBOR");
        h = fold(h, packet[1]);
    }
    return h;
}

void bench_profiles(void) {
    uint64_t start;
    start = now_ns();
    measure("dns-hop-limit", 8192, start, hops(), 0x1dc3e622e6095bc1);
    start = now_ns();
    measure("dns-label-limit", 8192, start, labels(), 0x298322b9f0ff705b);
    start = now_ns();
    measure("dns-dense", 4096, start, dense(), 0xe2c5825c8f43c001);
    start = now_ns();
    measure("cbor-depth", 4096, start, nested(), 0x6282268af531e12);
    start = now_ns();
    measure("cbor-map-order", 2048, start, keys(), 0xb6f5d054feb15876);
    start = now_ns();
    measure("cbor-int64", 2048, start, wide(), 0x1cc2ac5cc87aa7bb);
    start = now_ns();
    measure("cbor-tags", 2048, start, unsupported(1), 0x63389333ec602d61);
    start = now_ns();
    measure("cbor-indefinite", 2048, start, unsupported(0), 0xb141e24e129b6801);
}
