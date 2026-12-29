#include "prefixes.h"

static unsigned root(struct address a) {
    if (a.family == 4 && !a.hi && a.lo <= UINT32_MAX && a.bits <= 32) return 1;
    if (a.family == 6 && a.bits <= 128) return 2;
    return 0;
}

static unsigned bit(struct address a, unsigned i) {
    unsigned shift = (a.family == 4 ? 31 : 127) - i;
    return ((shift >= 64 ? a.hi : a.lo) >> (shift%64)) & 1;
}

/* Callers supply canonical networks from parse_network. Node 0 is absent,
   1 and 2 are the default routes, and other nodes extend those prefixes. */
int prefix_put(struct prefix_index *t, struct address network, unsigned value) {
    unsigned pos = root(network);
    if (!pos) return 0;
    for (unsigned i = 0; i < network.bits; ++i) {
        unsigned *edge = &t->nodes[pos].next[bit(network, i)];
        if (!*edge) {
            if (t->count == 256) return 0;
            check(t->used+3 < 1024, "prefix fixture node limit");
            *edge = 3 + t->used++;
        }
        pos = *edge;
    }
    unsigned *entry = &t->nodes[pos].entry;
    if (!*entry) {
        if (t->count == 256) return 0;
        *entry = ++t->count;
    }
    t->entries[*entry-1] = (struct route){network, value};
    return 1;
}

struct route prefix_best(const struct prefix_index *t, struct address ip) {
    unsigned best = 0, pos = root(ip);
    for (unsigned i = 0; pos; ++i) {
        if (t->nodes[pos].entry) best = t->nodes[pos].entry;
        if (i == ip.bits) break;
        pos = t->nodes[pos].next[bit(ip, i)];
    }
    return best ? t->entries[best-1] : (struct route){0};
}
