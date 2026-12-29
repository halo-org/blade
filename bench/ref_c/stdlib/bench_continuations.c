#define _POSIX_C_SOURCE 200809L
#include "continuations.h"
#include "../timer.h"

static uint64_t continuations(unsigned width, unsigned server, unsigned control) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 256; ++i) h = continuations_sample(h, i, width, server, control);
    return h;
}

void bench_continuations(void) {
    uint64_t start;
    start = now_ns();
    measure("ws-join-client-1-plain", 256, start, continuations(1, 0, 0), 0xb500898510e28e01);
    start = now_ns();
    measure("ws-join-client-1-ping", 256, start, continuations(1, 0, 1), 0xe186ed155477ac01);
    start = now_ns();
    measure("ws-join-client-125-plain", 256, start, continuations(125, 0, 0), 0xa3a80c488b265c01);
    start = now_ns();
    measure("ws-join-client-125-ping", 256, start, continuations(125, 0, 1), 0x1e168f817f19ea01);
    start = now_ns();
    measure("ws-join-client-126-plain", 256, start, continuations(126, 0, 0), 0x860fbbd7cdcc401);
    start = now_ns();
    measure("ws-join-client-126-ping", 256, start, continuations(126, 0, 1), 0x5ecfe3cec6c5e01);
    start = now_ns();
    measure("ws-join-client-255-plain", 256, start, continuations(255, 0, 0), 0x4fc214fa91944001);
    start = now_ns();
    measure("ws-join-client-255-ping", 256, start, continuations(255, 0, 1), 0x743efe1cb2c50601);
    start = now_ns();
    measure("ws-join-server-1-plain", 256, start, continuations(1, 1, 0), 0x9673a64b79840201);
    start = now_ns();
    measure("ws-join-server-1-ping", 256, start, continuations(1, 1, 1), 0xd3bbc0fb05626601);
    start = now_ns();
    measure("ws-join-server-125-plain", 256, start, continuations(125, 1, 0), 0x85ed0a7d1473c01);
    start = now_ns();
    measure("ws-join-server-125-ping", 256, start, continuations(125, 1, 1), 0x2ca24735546fa01);
    start = now_ns();
    measure("ws-join-server-126-plain", 256, start, continuations(126, 1, 0), 0x642e0dc6ec53ec01);
    start = now_ns();
    measure("ws-join-server-126-ping", 256, start, continuations(126, 1, 1), 0xb5d3709864661101);
    start = now_ns();
    measure("ws-join-server-255-plain", 256, start, continuations(255, 1, 0), 0xd49a55089bdf8601);
    start = now_ns();
    measure("ws-join-server-255-ping", 256, start, continuations(255, 1, 1), 0xf024ac7c014d4001);
}
