#define _POSIX_C_SOURCE 200809L
#include "markup.h"
#include "../timer.h"

enum markup_case { text, attrs, control, utf8, retry, sizing, overflow,
                   duplicate, bad_attr, context, mismatch, reset, depth };

static uint64_t observe(uint64_t h, struct mark_result r) {
    return fold(fold(fold(h, r.code), r.used), r.required);
}

static uint64_t buffer(uint64_t h, const uint8_t out[96]) {
    for (unsigned i = 0; i < 96; ++i) h = fold(h, out[i]);
    return h;
}

static uint64_t markup(enum markup_case op) {
    static const uint8_t raw[] = "<&>\"'AZ";
    static const uint8_t euro[] = {0xe2, 0x82, 0xac, '&'};
    uint64_t h = 1;
    for (unsigned i = 0; i < 512; ++i) {
        uint8_t out[96];
        memset(out, 0xa5, sizeof out);
        struct mark_writer w = {.used=i%4};
        w.measuring = op == sizing || op == overflow || op == depth;
        if (op == overflow) w.used = UINT64_MAX-i%32;
        struct mark_attr a[2] = {{"title", raw, i%8}, {"class", raw, 3}};
        unsigned count = op == attrs || op == duplicate || op == bad_attr || op == sizing ? 2 : 0;
        if (op == duplicate) a[1].key = "title";
        if (op == bad_attr) a[1].key = "style";
        struct mark_result r = mark_open(&w, out, 96, "span", a, count);
        h = observe(h, r);
        if (r.code == mark_attr || r.code == mark_duplicate) {
            h = buffer(h, out);
            h = observe(h, mark_open(&w, out, 96, "span", NULL, 0));
        }
        if (op == context) {
            h = observe(h, mark_open(&w, out, 96, "div", NULL, 0));
            h = observe(h, mark_open(&w, out, 96, "br", NULL, 0));
        }
        if (op == depth) {
            for (unsigned j = 0; j < 32; ++j)
                h = observe(h, mark_open(&w, out, 96, "span", NULL, 0));
        }
        if (op == reset) {
            h = buffer(h, out);
            w.used = 0;
        }
        uint8_t b = i;
        const uint8_t *src = raw;
        size_t n = i%8;
        if (op == control) { src = &b; n = 1; }
        if (op == utf8) { src = euro; n = i%5; }
        if (op == retry) {
            r = mark_text(&w, out, i%24, src, n);
            h = observe(h, r);
            h = buffer(h, out);
        }
        if (op != retry || r.code != mark_ok)
            h = observe(h, mark_text(&w, out, 96, src, n));
        if (op == mismatch) {
            h = observe(h, mark_close(&w, out, 96, "div"));
            h = observe(h, mark_finish(&w));
        }
        h = fold(h, w.depth);
        if (op == depth) {
            for (unsigned j = 0; j < 31; ++j)
                h = observe(h, mark_close(&w, out, 96, "span"));
        }
        h = observe(h, mark_close(&w, out, 96, "span"));
        h = observe(h, mark_finish(&w));
        h = buffer(fold(h, w.depth), out);
    }
    return h;
}

void bench_markup(void) {
    uint64_t start;
    start = now_ns();
    measure("html-text", 512, start, markup(text), 0x1392575348210d01);
    start = now_ns();
    measure("html-attributes", 512, start, markup(attrs), 0x25bfe8bc2eefa781);
    start = now_ns();
    measure("html-controls", 512, start, markup(control), 0x4c349fc0d15cabc1);
    start = now_ns();
    measure("html-utf8", 512, start, markup(utf8), 0xfa7b6c1db11f6b57);
    start = now_ns();
    measure("html-retry", 512, start, markup(retry), 0xef20552e30725bd7);
    start = now_ns();
    measure("html-measure", 512, start, markup(sizing), 0x78d732674e8dcb01);
    start = now_ns();
    measure("html-overflow", 512, start, markup(overflow), 0x51ebd08c1a991d41);
    start = now_ns();
    measure("html-duplicate", 512, start, markup(duplicate), 0xe41b82ba204fce01);
    start = now_ns();
    measure("html-bad-attr", 512, start, markup(bad_attr), 0x454e76e77d617c01);
    start = now_ns();
    measure("html-context", 512, start, markup(context), 0x18329a9194969401);
    start = now_ns();
    measure("html-mismatch", 512, start, markup(mismatch), 0x6b2a70e4dd2d1401);
    start = now_ns();
    measure("html-reset", 512, start, markup(reset), 0x8bb6c61b3117ea01);
    start = now_ns();
    measure("html-depth", 512, start, markup(depth), 0xb19f1b277716be01);
}
