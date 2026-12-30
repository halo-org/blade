#define _POSIX_C_SOURCE 200809L
#include "triswap.h"
#include "../timer.h"

static uint64_t triswap(unsigned n, unsigned bias) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = triswap_sample(h, i, n, bias);
    return h;
}

void bench_triswap(void) {
    uint64_t start;
    start = now_ns();
    measure("triswap-4-bias-2", 64, start, triswap(4, 2), 0xb68b6089696e4ec5);
    start = now_ns();
    measure("triswap-4-bias-4", 64, start, triswap(4, 4), 0x4da49a6a95ba01c9);
    start = now_ns();
    measure("triswap-4-bias-7", 64, start, triswap(4, 7), 0x1415d963f9c8b473);
    start = now_ns();
    measure("triswap-4-bias-12", 64, start, triswap(4, 12), 0x30357f79fae65c8e);
    start = now_ns();
    measure("triswap-6-bias-2", 64, start, triswap(6, 2), 0x49593ef2e7c3dca8);
    start = now_ns();
    measure("triswap-6-bias-4", 64, start, triswap(6, 4), 0x8e301db3f48826de);
    start = now_ns();
    measure("triswap-6-bias-7", 64, start, triswap(6, 7), 0x48c04e3aab650776);
    start = now_ns();
    measure("triswap-6-bias-12", 64, start, triswap(6, 12), 0xbb7ebe8a3654918e);
    start = now_ns();
    measure("triswap-8-bias-2", 64, start, triswap(8, 2), 0xb7e1b057236c15b2);
    start = now_ns();
    measure("triswap-8-bias-4", 64, start, triswap(8, 4), 0xc591a589e967888b);
    start = now_ns();
    measure("triswap-8-bias-7", 64, start, triswap(8, 7), 0xf39dae03666fc694);
    start = now_ns();
    measure("triswap-8-bias-12", 64, start, triswap(8, 12), 0xc06ab2b30aebbe59);
    start = now_ns();
    measure("triswap-10-bias-2", 64, start, triswap(10, 2), 0xa410af2452a7a5b3);
    start = now_ns();
    measure("triswap-10-bias-4", 64, start, triswap(10, 4), 0x75893218ab763fd7);
    start = now_ns();
    measure("triswap-10-bias-7", 64, start, triswap(10, 7), 0x0381c04f05bba7c9);
    start = now_ns();
    measure("triswap-10-bias-12", 64, start, triswap(10, 12), 0x8c830ca52717d694);
}
