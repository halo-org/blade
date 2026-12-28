#ifndef BLADE_REF_NUMBERS_H
#define BLADE_REF_NUMBERS_H

#include "reference.h"

enum notation { decimal, signed_decimal, hexadecimal };
struct number { int ok; uint64_t bits; };
struct number read_number(const uint8_t *s, size_t n, enum notation kind);
size_t write_number(uint8_t *out, size_t cap, uint64_t bits, enum notation kind);

#endif
