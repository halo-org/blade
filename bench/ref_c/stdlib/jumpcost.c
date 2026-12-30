#include "jumpcost.h"

struct trail {
    unsigned height[16], cost[16], paths[16];
    unsigned n, reach;
};

/* Traverse every route, including nonminimal prefixes. */
static void visit(struct trail *t, unsigned i, unsigned energy) {
    if (!t->paths[i] || energy < t->cost[i]) {
        t->cost[i] = energy;
        t->paths[i] = 1;
    } else if (energy == t->cost[i]) {
        ++t->paths[i];
    }
    for (unsigned j = i + 1; j < t->n && j <= i + t->reach; ++j) {
        unsigned a = t->height[i], b = t->height[j];
        visit(t, j, energy + (a < b ? b - a : a - b));
    }
}

uint64_t jumpcost_sample(uint64_t h, unsigned seed, unsigned n, unsigned reach) {
    check(seed < 64 && n && n <= 16 && reach && reach <= 5, "jump limits");
    struct trail t = {.n = n, .reach = reach};
    for (unsigned i = 0; i < n; ++i) {
        t.height[i] = (7*seed + 5*i + (i*(seed + 3*i) + seed*11)%29)%14;
        h = fold(h, t.height[i]);
    }
    visit(&t, 0, 0);
    for (unsigned i = 0; i < n; ++i) h = fold(fold(h, t.cost[i]), t.paths[i]);
    return h;
}
