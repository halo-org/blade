#ifndef BLADE_REF_OCTETS_H
#define BLADE_REF_OCTETS_H

#include "reference.h"

size_t read_scalar(const uint8_t *s, size_t n, size_t offset, uint32_t *value);
int compare_bytes(const uint8_t *a, size_t n, const uint8_t *b, size_t m);
int affix(const uint8_t *s, size_t n, const uint8_t *pattern, size_t m, int suffix);
size_t locate_byte(const uint8_t *s, size_t n, uint8_t key, int reverse);
size_t count_byte(const uint8_t *s, size_t n, uint8_t key);
size_t copy_bytes(uint8_t *out, size_t capacity, const uint8_t *s, size_t n);

#endif
