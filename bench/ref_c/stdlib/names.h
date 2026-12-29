#ifndef BLADE_REF_NAMES_H
#define BLADE_REF_NAMES_H

#include "wire.h"

size_t name_write(const uint8_t *labels, size_t size, uint8_t *out, size_t capacity);
size_t response_match(const uint8_t *query, size_t n, const uint8_t *response, size_t m);

#endif
