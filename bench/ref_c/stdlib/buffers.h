#ifndef BLADE_REF_BUFFERS_H
#define BLADE_REF_BUFFERS_H

#include "reference.h"

struct input { const uint8_t *data; size_t remaining; };
struct chunk { size_t count; unsigned stop; };
struct progress { size_t next; int complete; };
int refill(struct input *in, const uint8_t *data, size_t cap, size_t n);
unsigned peek_input(const struct input *in, size_t at);
unsigned take_byte(struct input *in);
struct chunk take_until(struct input *in, uint8_t *out, size_t cap, uint8_t end);
size_t append_bytes(uint8_t *buf, size_t cap, size_t *used, const uint8_t *src, size_t n);
int drain(uint8_t *buf, size_t *used, size_t n);
struct progress append_digits(uint8_t *buf, size_t cap, size_t *used, uint64_t x, size_t off);

#endif
