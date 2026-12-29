#ifndef BLADE_REF_INDICES_H
#define BLADE_REF_INDICES_H

#include "collections.h"

int read_bit(const uint64_t *words, size_t n, size_t index);
int replace_bit(uint64_t *words, size_t n, size_t index, int set);
size_t first_equal32(const uint32_t *a, size_t n, uint32_t key);
int order32(const void *left, const void *right);
int order64(const void *left, const void *right);

#endif
