#define _POSIX_C_SOURCE 200809L
#include "rankfold.h"
#include "../timer.h"

static uint64_t rankfold(unsigned n, unsigned reach) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = rankfold_sample(h, i, n, reach);
    return h;
}

void bench_rankfold(void) {
    uint64_t start;
    start = now_ns();
    measure("rankfold-8-reach-4", 64, start, rankfold(8, 4), 0xc70e485ac2c11f24);
    start = now_ns();
    measure("rankfold-8-reach-5", 64, start, rankfold(8, 5), 0x49b811f93863cc2a);
    start = now_ns();
    measure("rankfold-8-reach-6", 64, start, rankfold(8, 6), 0xd28b5001da1e780f);
    start = now_ns();
    measure("rankfold-8-reach-8", 64, start, rankfold(8, 8), 0xe12884e9b4dd8ba8);
    start = now_ns();
    measure("rankfold-13-reach-4", 64, start, rankfold(13, 4), 0x7f6b002ca46fa325);
    start = now_ns();
    measure("rankfold-13-reach-5", 64, start, rankfold(13, 5), 0xe1988b4cd3a184e9);
    start = now_ns();
    measure("rankfold-13-reach-6", 64, start, rankfold(13, 6), 0xc4b3962ba7f3db49);
    start = now_ns();
    measure("rankfold-13-reach-8", 64, start, rankfold(13, 8), 0xb37ad0fd5fa2fb39);
    start = now_ns();
    measure("rankfold-21-reach-4", 64, start, rankfold(21, 4), 0x7ff255717b1e6f73);
    start = now_ns();
    measure("rankfold-21-reach-5", 64, start, rankfold(21, 5), 0x98aef4a280c81b03);
    start = now_ns();
    measure("rankfold-21-reach-6", 64, start, rankfold(21, 6), 0xdeb08960f309d5bd);
    start = now_ns();
    measure("rankfold-21-reach-8", 64, start, rankfold(21, 8), 0x44fcf6ec3be6b2a3);
    start = now_ns();
    measure("rankfold-32-reach-4", 64, start, rankfold(32, 4), 0x24a01512e5a169d5);
    start = now_ns();
    measure("rankfold-32-reach-5", 64, start, rankfold(32, 5), 0x6399455d7737a925);
    start = now_ns();
    measure("rankfold-32-reach-6", 64, start, rankfold(32, 6), 0x5d9906bd17487085);
    start = now_ns();
    measure("rankfold-32-reach-8", 64, start, rankfold(32, 8), 0x0b083a80408cea6b);
}
