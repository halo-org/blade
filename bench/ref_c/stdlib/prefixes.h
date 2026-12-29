#ifndef BLADE_REF_PREFIXES_H
#define BLADE_REF_PREFIXES_H

#include "wire.h"

struct prefix_node { unsigned next[2], entry; };
struct prefix_index {
    struct prefix_node nodes[1024];
    struct route entries[256];
    unsigned used, count;
};

int prefix_put(struct prefix_index *t, struct address network, unsigned value);
struct route prefix_best(const struct prefix_index *t, struct address ip);

#endif
