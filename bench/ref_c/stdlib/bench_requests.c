#define _POSIX_C_SOURCE 200809L
#include "requests.h"
#include "../timer.h"

static uint64_t requests(unsigned n, int chunked) {
    uint64_t h = 1;
    for (unsigned seed = 0; seed < 256; ++seed)
        h = request_roundtrip(h, n, seed, chunked);
    return h;
}

void bench_requests(void) {
    uint64_t start;
    start = now_ns();
    measure("request-fixed-0", 256, start, requests(0, 0), 0x7512f46223f0e8b5);
    start = now_ns();
    measure("request-fixed-1", 256, start, requests(1, 0), 0x7980ab2800f99a49);
    start = now_ns();
    measure("request-fixed-15", 256, start, requests(15, 0), 0x20e00750723dbfca);
    start = now_ns();
    measure("request-fixed-16", 256, start, requests(16, 0), 0x5dfc56b84b0256b5);
    start = now_ns();
    measure("request-fixed-99", 256, start, requests(99, 0), 0xcdee772d1c95f8b3);
    start = now_ns();
    measure("request-fixed-100", 256, start, requests(100, 0), 0xe1002a00ef033b7c);
    start = now_ns();
    measure("request-fixed-127", 256, start, requests(127, 0), 0x9dc9e6f7fb0b9bb6);
    start = now_ns();
    measure("request-fixed-192", 256, start, requests(192, 0), 0x45d74bb32333caeb);
    start = now_ns();
    measure("request-chunk-0", 256, start, requests(0, 1), 0x7c4565e70813deaf);
    start = now_ns();
    measure("request-chunk-1", 256, start, requests(1, 1), 0x3a15a45145f1a843);
    start = now_ns();
    measure("request-chunk-15", 256, start, requests(15, 1), 0xaae8d544e69331f8);
    start = now_ns();
    measure("request-chunk-16", 256, start, requests(16, 1), 0x2368e710c6d52773);
    start = now_ns();
    measure("request-chunk-99", 256, start, requests(99, 1), 0x93321f48a228e2cb);
    start = now_ns();
    measure("request-chunk-100", 256, start, requests(100, 1), 0xff88e7582bace728);
    start = now_ns();
    measure("request-chunk-127", 256, start, requests(127, 1), 0x72c09104ae3ea5ea);
    start = now_ns();
    measure("request-chunk-192", 256, start, requests(192, 1), 0x9634f271873e4073);
}
