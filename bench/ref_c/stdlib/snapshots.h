#ifndef BLADE_REF_SNAPSHOTS_H
#define BLADE_REF_SNAPSHOTS_H

#include "reference.h"

enum sum_kind { sum_ieee, sum_castagnoli, sum_adler, sum_fnv };

uint64_t start_sum(enum sum_kind kind);
uint64_t extend_sum(enum sum_kind kind, uint64_t state, const uint8_t *s, size_t n);
uint64_t finish_sum(enum sum_kind kind, uint64_t state);

#endif
