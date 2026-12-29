#ifndef BLADE_REF_RECORDS_H
#define BLADE_REF_RECORDS_H

#include "wire.h"

size_t expand_record(const uint8_t *wire, size_t n, size_t offset, uint8_t *out,
                     size_t capacity, size_t *written);

#endif
