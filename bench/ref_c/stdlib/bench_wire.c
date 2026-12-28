#define _POSIX_C_SOURCE 200809L
#include "wire.h"
#include "../timer.h"

static void parse_wire(void) {
    static const uint8_t get[] = "GET /v2/orders/198?limit=15 HTTP/1.1\r\n"
        "Host: store.example.org\r\nAccept: application/json\r\n"
        "User-Agent: client/2.4\r\nConnection: keep-alive\r\n\r\n";
    uint64_t hash = 1, start = now_ns();
    for (unsigned i = 0; i < 8192; ++i)
        check(http_read(get, sizeof get - 1, &hash), "GET request");
    measure("http", 8192*(sizeof get - 1), start, hash, 0x6183f2c4c1128001);

    uint8_t frame[516] = {0x81,126,2,0}, masked[520] = {0x81,254,2,0,0x37,0xfa,0x21,0x3d};
    for (size_t i = 0; i < 512; ++i) frame[4+i] = 32 + i%89;
    for (size_t i = 0; i < 8; ++i) memcpy(frame + 47 + i*64, "\xe2\x82\xac", 3);
    memcpy(masked + 8, frame + 4, 512);
    ws_mask(masked + 8, 512, 0x37fa213d, 0);
    for (int client = 0; client < 2; ++client) {
        const uint8_t *src = client ? masked : frame;
        size_t n = client ? sizeof masked : sizeof frame;
        uint8_t out[512];
        hash = 1;
        start = now_ns();
        for (size_t i = 0; i < 2048; ++i) {
            size_t used = ws_text(src, n, client, out, sizeof out);
            check(used == sizeof out, "WebSocket text");
            hash = fold(hash, out[i % used]);
        }
        measure(client ? "websocket-masked" : "websocket", 2048*n, start, hash, 0x3783ecc5728ab869);
        check(!memcmp(out, frame + 4, 512), "WebSocket round trip");
    }
    frame[1] = 0x79;
    hash = 1;
    start = now_ns();
    for (size_t i = 0; i < 2048; ++i) {
        check(cbor_valid(frame + 1, 515), "CBOR text");
        hash = fold(hash, frame[1 + i%515]);
    }
    measure("cbor", 515*2048, start, hash, 0x98c5fb990b03c0fd);

    static const uint8_t answer[] = "\7service\12production\7example\3com\0"
        "\0\1\0\1\0\0\0\74\0\4\300\0\2\12";
    struct dns_answer record;
    hash = 1;
    start = now_ns();
    for (size_t i = 0; i < 32768; ++i) {
        check(dns_read(answer, sizeof answer - 1, &record), "DNS A record");
        hash = fold(hash, record.ttl + record.owner[i % record.size]);
    }
    measure("dns", 32768*(sizeof answer - 1), start, hash, 0x3a6762964dc4c001);
}

static void write_wire(void) {
    uint8_t data[1024], wire[1032];
    for (size_t i = 0; i < sizeof data; ++i) data[i] = 63 + 97*i;
    for (int response = 0; response < 2; ++response) {
        uint64_t hash = 1, start = now_ns();
        for (size_t i = 0; i < 32768; ++i) {
            size_t n = http_write(wire, 512, response, i & 1, data, 128);
            check(n > 128, "HTTP encoding");
            hash = fold(hash, n + wire[(i >> 1) % n]);
        }
        measure(response ? "http-response" : "http-request", 32768, start, hash,
                response ? 0xa688e5d1e1155f2b : 0x65adf02376a3fec2);
    }
    for (int server = 0; server < 2; ++server) {
        uint64_t hash = 1, start = now_ns();
        for (size_t i = 0; i < 8192; ++i) {
            uint32_t key = 0x12345678 + i;
            size_t split = i%1025;
            size_t n = ws_write(wire, split, 0, server, key, data, sizeof data);
            check(n == split, "WebSocket split");
            n += ws_write(wire + split, sizeof wire - split, split, server, key, data, sizeof data);
            check(n == (server ? 1028 : 1032), "WebSocket frame");
            hash = fold(hash, n + wire[i*17 % n]);
        }
        measure(server ? "ws-server" : "ws-client", 8192, start, hash,
                server ? 0xf1aff79809d828a1 : 0x4755646f1bbb32be);
    }
    uint64_t hash = 1, start = now_ns();
    for (size_t i = 0; i < 8192; ++i) {
        ws_mask(data, sizeof data, 0xa5d41c32 + i, i);
        hash = fold(hash, data[(i >> 2) & 1023]);
    }
    measure("ws-mask", 8192, start, hash, 0x68ae7ac785131d61);
}

static uint64_t h2_frames(void) {
    struct h2 state = {0};
    uint8_t wire[265], sent[256], received[256];
    for (unsigned i = 0; i < 256; ++i) sent[i] = 13*i + 31;
    size_t settings = h2_write(wire, sizeof wire, 0, 0, NULL, 0);
    check(settings == 33 && h2_read(&state, wire, settings, received, 256) == 1, "HTTP/2 settings");
    uint64_t hash = 1;
    for (unsigned i = 0; i < 131072; ++i) {
        unsigned probe = i & 255, stream = 2*probe + 1;
        int headers = (i & 7) == 0;
        sent[probe] = i >> 8;
        size_t n = h2_write(wire, sizeof wire, stream, headers, sent, sizeof sent);
        check(n == sizeof wire, "HTTP/2 frame");
        size_t split = (i & 3) ? i%n : i%9;
        if (split) check(h2_read(&state, wire, split, received, 256) == 0, "partial frame");
        check(h2_read(&state, wire + split, n - split, received, 256) == 1, "complete frame");
        if (!headers) check(h2_credit(&state, 65535, 65535), "HTTP/2 credit");
        check(state.stream == stream && state.header[3] == headers && state.length == 256,
              "HTTP/2 event");
        hash = fold(hash, state.stream + received[probe]);
    }
    check(!state.used && !state.needs_credit, "HTTP/2 end");
    return hash;
}

static void routing(void) {
    static const char *const networks[] = {
        "192.0.2.123/24", "10.0.0.1/8", "198.51.100.17/32", "203.0.113.129/25",
        "2001:db8:1122:3344::ffff/64", "fe80::c3:eff:fe42:122/96",
        "::ffff:192.0.2.15/120", "2001:db8:0:abcd:1234:5678:90ab:cdef/128"
    };
    uint64_t start = now_ns();
    measure("h2-frame", 131072, start, h2_frames(), 0x299ffe6b80496801);
    for (unsigned wide = 0; wide < 2; ++wide) {
        uint64_t hash = 1;
        start = now_ns();
        for (unsigned i = 0; i < 262144; ++i) {
            struct address a;
            check(parse_network(networks[4*wide + (i & 3)], &a) && a.family == (wide ? 6u : 4u),
                  "parse CIDR");
            hash = fold(fold(hash, a.hi), a.lo + a.bits);
        }
        measure(wide ? "ipv6-cidr" : "ipv4-cidr", 262144, start, hash,
                wide ? 0x42b4ecbcb8e80001 : 0x2cdff5ccd0000001);
    }
    struct route routes[256];
    for (unsigned i = 0; i < 64; ++i) {
        uint64_t base = 0x0a000000 + (i << 16), net = 0x20010db800000000 + (i << 16);
        routes[4*i] = (struct route){{0, base, 4, 16}, i+1};
        routes[4*i+1] = (struct route){{net, 0, 6, 48}, i+65};
        routes[4*i+2] = (struct route){{0, base+256, 4, 24}, i+129};
        routes[4*i+3] = (struct route){{net+1, 0, 6, 64}, i+193};
    }
    uint64_t seed = 20261228, hash = 1;
    start = now_ns();
    for (unsigned i = 0; i < 32768; ++i) {
        seed = seed*UINT64_C(6364136223846793005) + UINT64_C(1442695040888963407);
        unsigned key = (seed >> 32) & 127, sub = (seed >> 42) & 1, wide = (seed >> 54) & 1;
        uint64_t hi = 0x20010db800000000 | (key << 16) | sub;
        uint64_t lo = 0x0a000000 | (key << 16) | (sub << 8) | (seed & 255);
        struct address ip = wide ? (struct address){hi, seed, 6, 128} :
                                   (struct address){0, lo, 4, 32};
        struct route best = lookup(routes, 256, ip);
        check(best.value == (key < 64 ? 1 + key + 64*wide + 128*sub : 0), "route");
        hash = fold(hash, best.value + best.network.bits);
    }
    measure("route-lookup", 32768, start, hash, 0xb497db334146dee3);
}

static void documents(void) {
    uint8_t wire[1031] = {0xa1,0x62,'i','d',0x79,4,0}, items[1027] = {0x99,4,0};
    for (size_t i = 0; i < 1024; ++i) {
        wire[i+7] = 32 + i%95;
        items[i+3] = i%24;
    }
    for (size_t j = 0; j < 16; ++j) memcpy(wire + 38 + 64*j, "\xe2\x82\xac", 3);
    for (int array = 0; array < 2; ++array) {
        const uint8_t *src = array ? items : wire;
        size_t n = array ? sizeof items : sizeof wire, reps = array ? 512 : 4096;
        uint64_t hash = 1, start = now_ns();
        for (size_t i = 0; i < reps; ++i) {
            check(cbor_valid(src, n), "CBOR item");
            hash = fold(hash, src[i % n]);
        }
        measure(array ? "cbor-items" : "cbor-text", reps, start, hash,
                array ? 0xc9dee0cc0b9cd2e8 : 0xf9069700f5183811);
    }
    uint8_t dst[4096];
    uint64_t hash = 1, start = now_ns();
    for (size_t i = 0; i < 2048; ++i) {
        size_t n = html_link("https://example.org/rows?id=12&source=test", wire + 7, 1024,
                             dst, sizeof dst);
        check(n > 0, "HTML render");
        hash = fold(hash, n + dst[i % n]);
    }
    measure("html", 2048, start, hash, 0x1ecc47440546f2f1);
}

void bench_wire(void) {
    parse_wire();
    write_wire();
    routing();
    documents();
}
