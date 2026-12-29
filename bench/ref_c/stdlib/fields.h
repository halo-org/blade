#ifndef BLADE_REF_FIELDS_H
#define BLADE_REF_FIELDS_H

#include "reference.h"

struct csv_in { int pending, quoted, after_quote, cr, bad; };
struct field { size_t consumed, written; unsigned kind; };
struct field next_field(struct csv_in *r, const uint8_t *src, size_t n,
                        uint8_t *dst, size_t cap, int final);
size_t field_size(const uint8_t *src, size_t n, int last);
size_t put_field(uint8_t *dst, size_t cap, const uint8_t *src, size_t n, int last);

#endif
