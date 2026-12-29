#include "reachsets.h"

uint64_t reachsets_sample(uint64_t h, unsigned seed, unsigned n, unsigned fan) {
    check(seed < 64 && n && n <= 32 && fan && fan <= 4, "graph limits");
    unsigned edges[32][4], degree[32] = {0};
    for (unsigned v = 0; v < n; ++v) {
        uint64_t direct = 0;
        for (unsigned k = 0; k < fan; ++k) {
            if ((seed + v + k) % 7 == 0) continue;
            unsigned to = (seed + 7*v + v*v + 13*k + 3*k*v) % n;
            edges[v][degree[v]++] = to;
            direct |= UINT64_C(1) << to;
        }
        h = fold(h, direct);
    }
    /* Require a nonempty path. A search only marks its source on a cycle. */
    unsigned cyclic = 0;
    for (unsigned start = 0; start < n; ++start) {
        unsigned stack[32], top = 0, here = start, count = 0;
        uint8_t seen[32] = {0};
        uint64_t reached = 0;
        for (;;) {
            for (unsigned i = 0; i < degree[here]; ++i) {
                unsigned to = edges[here][i];
                if (seen[to]) continue;
                seen[to] = 1;
                stack[top++] = to;
                reached |= UINT64_C(1) << to;
                ++count;
            }
            if (!top) break;
            here = stack[--top];
        }
        cyclic += seen[start];
        h = fold(fold(h, reached), count);
    }
    return fold(h, cyclic);
}
