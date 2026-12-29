#ifndef BLADE_REF_SPANS_H
#define BLADE_REF_SPANS_H

#include "reference.h"

size_t span_search(const uint8_t *src, size_t n, const uint8_t *needle, size_t width);
size_t span_strip(const uint8_t *src, size_t n, size_t *offset);

#endif
