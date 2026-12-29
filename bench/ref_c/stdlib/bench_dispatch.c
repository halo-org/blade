#define _POSIX_C_SOURCE 200809L
#include "dispatch.h"
#include "../timer.h"

enum pattern { split, partial, retry, blocked, pipeline, premature, excessive,
               empty, oversized, truncated, drain, disconnect, timeout };

static uint64_t trace(uint64_t h, struct echo_session *c, enum signal_kind event,
                      const uint8_t *data, size_t n) {
    struct plan p = dispatch(c, event, data, n);
    h = fold(fold(fold(fold(h, p.action), p.used), p.from), p.to);
    if (p.action == writing)
        for (size_t j = p.from; j < p.to; ++j) h = fold(h, c->bytes[j]);
    return h;
}

static uint64_t scenario(enum pattern op) {
    uint64_t h = 1;
    uint8_t wire[66];
    for (size_t i = 0; i < 2048; ++i) {
        struct echo_session c = {0};
        size_t n = 2 + 37*i%63, cut = i%n;
        wire[0] = op == empty ? 0 : op == oversized ? 64+i%192 : n-1;
        h = fold(h, wire[0]);
        for (size_t j = 1; j < n; ++j) wire[j] = i+13*j;
        wire[n] = 1;
        wire[n+1] = i;
        if (op == premature) {
            h = trace(h, &c, sent_bytes, NULL, cut);
        } else if (op == split || op == retry || op == truncated || op == disconnect) {
            h = trace(h, &c, input_bytes, wire, cut);
            if (op == retry) h = trace(h, &c, would_block, NULL, 0);
            if (op == truncated) h = trace(h, &c, end_input, NULL, 0);
            if (op == disconnect) h = trace(h, &c, reset_peer, NULL, 0);
            h = trace(h, &c, input_bytes, wire+cut, n-cut);
        } else {
            h = trace(h, &c, input_bytes, wire, n+2);
            if (op == timeout) h = trace(h, &c, idle_timeout, NULL, 0);
            if (op == excessive) h = trace(h, &c, sent_bytes, NULL, n+1);
            if (op == blocked) h = trace(h, &c, input_bytes, wire+n, 2);
            if (op == drain) h = trace(h, &c, end_input, NULL, 0);
        }
        if (op == partial || op == drain || op == retry) {
            h = trace(h, &c, sent_bytes, NULL, cut);
            if (op == retry) h = trace(h, &c, would_block, NULL, 0);
            h = trace(h, &c, sent_bytes, NULL, n-cut);
        } else h = trace(h, &c, sent_bytes, NULL, n);
        if (op == pipeline) {
            h = trace(h, &c, input_bytes, wire+n, 2);
            h = trace(h, &c, sent_bytes, NULL, 2);
        }
        h = trace(h, &c, end_input, NULL, 0);
    }
    return h;
}

void bench_dispatch(void) {
    uint64_t start;
    start = now_ns();
    measure("dispatch-split", 2048, start, scenario(split), 0xdf25bc39776d73a5);
    start = now_ns();
    measure("dispatch-partial", 2048, start, scenario(partial), 0x4584886233039690);
    start = now_ns();
    measure("dispatch-retry", 2048, start, scenario(retry), 0x16949b1d0bf21451);
    start = now_ns();
    measure("dispatch-blocked", 2048, start, scenario(blocked), 0x7dde22bf1e78e1d3);
    start = now_ns();
    measure("dispatch-pipeline", 2048, start, scenario(pipeline), 0x2eae7cf77a728eeb);
    start = now_ns();
    measure("dispatch-premature", 2048, start, scenario(premature), 0xb20cfd2c4b4aa2f5);
    start = now_ns();
    measure("dispatch-excessive", 2048, start, scenario(excessive), 0x30581b0513be2cb1);
    start = now_ns();
    measure("dispatch-empty", 2048, start, scenario(empty), 0xd24be18d7517f001);
    start = now_ns();
    measure("dispatch-oversized", 2048, start, scenario(oversized), 0x498ca80770634c01);
    start = now_ns();
    measure("dispatch-truncated", 2048, start, scenario(truncated), 0x49a8e9d1053d4d14);
    start = now_ns();
    measure("dispatch-drain", 2048, start, scenario(drain), 0x3f9f661149cfc42a);
    start = now_ns();
    measure("dispatch-disconnect", 2048, start, scenario(disconnect), 0x623ee4ed462c974);
    start = now_ns();
    measure("dispatch-timeout", 2048, start, scenario(timeout), 0x16ae05a373e5f9bd);
}
