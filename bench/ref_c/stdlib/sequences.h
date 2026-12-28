#ifndef BLADE_REF_SEQUENCES_H
#define BLADE_REF_SEQUENCES_H

#include "reference.h"

size_t seq_count(const uint32_t *xs, size_t n, uint32_t cut);
size_t seq_find(const uint32_t *xs, size_t n, uint32_t key, int reverse);
int seq_any(const uint32_t *xs, size_t n, uint32_t key);
int seq_all(const uint32_t *xs, size_t n, uint32_t cut);
size_t seq_extreme(const uint32_t *xs, size_t n, uint32_t mask, int maximum);
uint64_t seq_fold(const uint32_t *xs, size_t n, uint64_t seed);
uint64_t seq_indexed(const uint32_t *xs, size_t n, uint64_t seed);
uint64_t seq_select(const uint32_t *xs, size_t n, uint64_t seed, uint32_t cut);
size_t seq_map(const uint32_t *xs, size_t n, uint32_t *out, uint32_t bias);
size_t seq_filter(const uint32_t *xs, size_t n, uint32_t *out, uint32_t cut);
int seq_sorted(const uint32_t *xs, size_t n);
size_t seq_rank(const uint32_t *xs, size_t n, uint32_t key);

#endif
