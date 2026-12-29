#ifndef BLADE_REF_HOSTDATA_H
#define BLADE_REF_HOSTDATA_H

#include "reference.h"

int host_path(const uint8_t *src, size_t n);
size_t host_copy(const uint8_t *src, size_t n, uint8_t *dst, size_t room, int arg);
size_t host_record(unsigned level, const uint8_t *tag, size_t n, uint64_t value,
                   uint8_t out[32]);

#endif
