#define _POSIX_C_SOURCE 200809L
#include "buffers.h"
#include "../timer.h"

enum read_op { peek, bytes, recommit, lines, full, split };
enum write_op { singles, slices, slide, retain };
enum digit_op { resume, offset, prefill };

static uint64_t absorb(uint64_t h, const uint8_t *data, size_t n) {
    for (size_t i = 0; i < n; ++i) h = fold(h, data[i]);
    return h;
}

static uint64_t reads(enum read_op op) {
    uint8_t data[64], out[64];
    for (unsigned j = 0; j < 64; ++j) data[j] = (17*j + 3) % 32;
    uint64_t h = 1;
    for (size_t i = 0; i < 4096; ++i) {
        size_t n = 37*i % 65;
        struct input in = {0};
        check(refill(&in, data, 64, n), "initial input");
        if (op == peek) {
            h = fold(h, peek_input(&in, 0));
            h = fold(h, peek_input(&in, i % 64));
            h = fold(h, peek_input(&in, n));
        } else if (op == bytes) {
            for (size_t j = 0; j <= n; ++j) h = fold(h, take_byte(&in));
        } else if (op == recommit) {
            h = fold(h, take_byte(&in));
            h = fold(h, refill(&in, data, 64, 65));
            h = fold(h, refill(&in, data, 64, 64-n));
            h = fold(h, peek_input(&in, 0));
        } else {
            size_t cap = op == full ? n : i % 65;
            uint8_t end = op == full ? 255 : op == lines ? 10 : i % 32;
            for (int j = 0; j < 2; ++j) {
                struct chunk part = take_until(&in, out, j ? 64 : cap, end);
                h = fold(fold(h, part.stop), part.count);
                h = absorb(h, out, part.count);
            }
        }
        h = fold(h, in.remaining);
    }
    return h;
}

static uint64_t writes(enum write_op op) {
    uint8_t data[64], out[32];
    for (unsigned j = 0; j < 64; ++j) data[j] = 71*j + 5;
    uint64_t h = 1;
    for (size_t i = 0; i < 4096; ++i) {
        size_t used = 0, n = 13*i % 33;
        if (op == singles) {
            for (size_t j = 0; j <= 32; ++j)
                h = fold(h, append_bytes(out, 32, &used, data + (j+i)%64, 1));
        } else {
            size_t first = op == slide ? 32 : n;
            h = fold(h, append_bytes(out, 32, &used, data, first));
            if (op == slide) h = fold(h, drain(out, &used, n));
            if (op == retain) h = fold(h, drain(out, &used, n+1));
            h = fold(h, append_bytes(out, 32, &used, data+32, i%33));
        }
        h = absorb(fold(h, used), out, used);
    }
    return h;
}

static uint64_t digits(enum digit_op op) {
    uint8_t out[32], filler[32] = {0};
    uint64_t h = 1;
    for (size_t i = 0; i < 4096; ++i) {
        size_t used = 0, cap = op == resume ? 11 : 32;
        uint64_t x = UINT64_MAX - 31007*i;
        if (op == prefill) check(append_bytes(out, cap, &used, filler, i%33) == i%33, "prefill");
        struct progress a = append_digits(out, cap, &used, x, op == offset ? i%22 : 0);
        h = absorb(fold(fold(h, a.next), a.complete), out, used);
        if (op == resume) {
            check(drain(out, &used, used), "flush");
            struct progress b = append_digits(out, cap, &used, x, a.next);
            check(b.complete, "decimal completion");
            h = absorb(fold(h, b.next), out, used);
        }
    }
    return h;
}

void bench_buffers(void) {
    uint64_t start;
    start = now_ns();
    measure("input-peek", 4096, start, reads(peek), 0x531ce20a16d0bfd);
    start = now_ns();
    measure("input-drain", 4096, start, reads(bytes), 0x193b7f6e05d3ba8f);
    start = now_ns();
    measure("input-recommit", 4096, start, reads(recommit), 0x6d0d6bcf61a177c0);
    start = now_ns();
    measure("input-lines", 4096, start, reads(lines), 0x5eba3e445478a6b0);
    start = now_ns();
    measure("input-full", 4096, start, reads(full), 0x656a5213df8ab907);
    start = now_ns();
    measure("input-delimiter", 4096, start, reads(split), 0xe926297ac48e4a5d);
    start = now_ns();
    measure("output-bytes", 4096, start, writes(singles), 0xa6789f43a2ae8001);
    start = now_ns();
    measure("output-slices", 4096, start, writes(slices), 0x1cba1be36d25a40a);
    start = now_ns();
    measure("output-slide", 4096, start, writes(slide), 0x69b3abf7e76b6e47);
    start = now_ns();
    measure("output-retain", 4096, start, writes(retain), 0x3045f912a23b18a0);
    start = now_ns();
    measure("decimal-resume", 4096, start, digits(resume), 0x4607fca31d4754bf);
    start = now_ns();
    measure("decimal-offset", 4096, start, digits(offset), 0xf878c8fabbf721c5);
    start = now_ns();
    measure("decimal-prefill", 4096, start, digits(prefill), 0x4fc2a90fba1dcc06);
}
