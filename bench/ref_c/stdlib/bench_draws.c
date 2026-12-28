#define _POSIX_C_SOURCE 200809L
#include "draws.h"
#include "../timer.h"

static uint64_t words(void) {
    uint64_t state = 17, h = 1;
    for (size_t i = 0; i < 65536; ++i) h = fold(h, draw(&state, 0, UINT64_MAX));
    return fold(h, state);
}

static uint64_t narrow(void) {
    uint64_t state = 17, h = 1;
    for (size_t i = 0; i < 65536; ++i) {
        uint8_t tag = draw(&state, 17, 250);
        uint32_t id = draw(&state, 65536, UINT32_MAX);
        h = fold(fold(h, tag), id);
    }
    return fold(h, state);
}

static uint64_t crossing(void) {
    uint64_t state = 17, h = 1;
    for (size_t i = 0; i < 65536; ++i) {
        int64_t x = draw_signed(&state, -1024, i % 2048);
        h = fold(h, (uint64_t)x);
    }
    return fold(h, state);
}

static uint64_t bytes(int variable) {
    uint8_t buf[127];
    uint64_t state = 17, h = 1;
    for (size_t i = 0; i < 2048; ++i) {
        size_t n = sizeof buf;
        if (variable) n = draw_slice(&state, buf, n, i%128);
        else draw_bytes(&state, buf, n);
        check(n >= i%128 && n <= sizeof buf, "generated slice length");
        h = fold(h, n);
        for (size_t j = 0; j < n; ++j) h = fold(h, buf[j]);
    }
    return fold(h, state);
}

enum plan { sorted, actions, range, chunks, faults };

static uint64_t batch(enum plan plan) {
    uint64_t state = 17, h = 1, data[64];
    for (size_t i = 0; i < 512; ++i) {
        switch (plan) {
        case sorted: draw_sorted(&state, data, 64, 12); break;
        case actions: draw_actions(&state, data, 64, 7, 20); break;
        case range: draw_range(&state, data, 64, UINT64_MAX-i, UINT64_MAX); break;
        case chunks:
        case faults: draw_range(&state, data, 64, plan == chunks, 1+i%16); break;
        }
        for (size_t j = 0; j < 64; ++j) h = fold(h, data[j]);
    }
    return fold(h, state);
}

void bench_draws(void) {
    uint64_t start;
    start = now_ns();
    measure("gen-full-width", 65536, start, words(), 0xd953b6df15a20856);
    start = now_ns();
    measure("gen-narrow", 65536, start, narrow(), 0x8d1cca4aca2abc46);
    start = now_ns();
    measure("gen-signed", 65536, start, crossing(), 0x8263b28a2ccc144);
    start = now_ns();
    measure("gen-bytes", 2048, start, bytes(0), 0xc5d7de0d744fc635);
    start = now_ns();
    measure("gen-byte-slice", 2048, start, bytes(1), 0x50934f1711285f92);
    start = now_ns();
    measure("gen-sorted", 512, start, batch(sorted), 0x9b9b8eb12efa0cca);
    start = now_ns();
    measure("gen-actions", 512, start, batch(actions), 0x71242e86339eca9a);
    start = now_ns();
    measure("gen-range", 512, start, batch(range), 0x3833a515fed50e17);
    start = now_ns();
    measure("gen-chunks", 512, start, batch(chunks), 0xe9b9e3a47192f571);
    start = now_ns();
    measure("gen-faults", 512, start, batch(faults), 0xc4d0983aa1042bc2);
}
