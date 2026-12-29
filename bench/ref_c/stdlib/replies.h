#ifndef BLADE_REF_REPLIES_H
#define BLADE_REF_REPLIES_H

#include "reference.h"

size_t put_reply(uint8_t *out, size_t cap, unsigned status, const char *reason,
                 size_t width, const uint8_t *body, size_t n, int chunked);

#endif
