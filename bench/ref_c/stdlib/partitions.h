#ifndef BLADE_REF_PARTITIONS_H
#define BLADE_REF_PARTITIONS_H

#include "reference.h"

uint64_t selected_keys(uint64_t h, const uint64_t *keys, size_t n,
                       uint64_t mask, uint64_t query);

#endif
