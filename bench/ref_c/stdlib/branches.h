#ifndef BLADE_REF_BRANCHES_H
#define BLADE_REF_BRANCHES_H

#include "reference.h"

struct ordered_item { uint64_t key, value; };
struct ordered { size_t size; struct ordered_item items[128]; };

int ordered_put(struct ordered *a, uint64_t key, uint64_t value);
int ordered_drop(struct ordered *a, uint64_t key);
const struct ordered_item *ordered_bound(const struct ordered *a, uint64_t key);
const struct ordered_item *ordered_edge(const struct ordered *a, int last);
size_t ordered_scan(const struct ordered *a, uint64_t lo, uint64_t hi,
                    uint64_t keys[128], uint64_t values[128]);

#endif
