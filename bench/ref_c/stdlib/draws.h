#ifndef BLADE_REF_DRAWS_H
#define BLADE_REF_DRAWS_H

#include "reference.h"

uint64_t draw(uint64_t *state, uint64_t low, uint64_t high);
int64_t draw_signed(uint64_t *state, int64_t low, int64_t high);
void draw_bytes(uint64_t *state, uint8_t *out, size_t n);
size_t draw_slice(uint64_t *state, uint8_t *out, size_t n, size_t min);
void draw_range(uint64_t *state, uint64_t *out, size_t n, uint64_t low, uint64_t high);
void draw_sorted(uint64_t *state, uint64_t *out, size_t n, uint64_t high);
void draw_actions(uint64_t *state, uint64_t *out, size_t n, unsigned kinds, uint8_t max_arg);

#endif
