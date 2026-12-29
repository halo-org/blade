#ifndef BLADE_REF_CBOROUT_H
#define BLADE_REF_CBOROUT_H

#include "reference.h"

/* One integer, byte string or ASCII text string. Zero means no space. */
size_t put_scalar(unsigned major, uint64_t arg, const uint8_t *data,
                  uint8_t *dst, size_t capacity);

#endif
