#ifndef BLADE_REF_PROBES_H
#define BLADE_REF_PROBES_H

#include "reference.h"

struct dictionary {
    uint64_t key[64], value[64];
    size_t size, capacity;
};

int dict_get(const struct dictionary *d, uint64_t key, uint64_t *out);
int dict_put(struct dictionary *d, uint64_t key, uint64_t value);
int dict_delete(struct dictionary *d, uint64_t key);

#endif
