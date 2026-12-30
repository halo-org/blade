#include "gatewalk.h"

struct network {
    unsigned n, gate[32][32], load[32];
};

static int travel(struct network *net, unsigned from, unsigned v, unsigned target) {
    if (v == target) return 1;
    for (unsigned i = 0; i < net->n; ++i) {
        unsigned gate = net->gate[v][i];
        if (i != from && gate && travel(net, v, i, target)) {
            ++net->load[gate];
            return 1;
        }
    }
    return 0;
}

uint64_t gatewalk_sample(uint64_t h, unsigned seed, unsigned n, unsigned trips) {
    check(seed < 64 && n && n <= 32 && trips && trips <= 32, "gate traffic limits");
    struct network net = {.n = n};
    for (unsigned i = 1; i < n; ++i) {
        unsigned p = seed*(i*i + 13*i + 7)%109%i;
        net.gate[p][i] = net.gate[i][p] = i;
        h = fold(h, p);
    }
    for (unsigned i = 0; i < trips; ++i) {
        unsigned u = (17*seed + 13*i + 7*i*seed)%n;
        unsigned v = (11*seed + 19*i + (seed + 3)*i*i%101)%n;
        h = fold(fold(h, u), v);
        check(travel(&net, n, u, v), "missing gate path");
    }
    for (unsigned i = 1; i < n; ++i) h = fold(h, net.load[i]);
    return h;
}
