#ifndef STDLIB_EXCHANGE_H
#define STDLIB_EXCHANGE_H

#include "wire.h"

int request_batch(const uint8_t *wire, size_t n, size_t count, uint64_t *hash);
struct writer { unsigned ready, continuation, status; };
size_t h2_control(struct writer *tx, uint8_t *wire, uint8_t op, uint8_t flags,
                  uint32_t id, const uint8_t *src, size_t n, uint32_t conn, uint32_t stream);
struct fragment { uint8_t word[4]; size_t have; };
size_t ws_frame(struct fragment *tx, uint8_t *out, uint8_t op, int final, uint32_t key,
                const uint8_t *msg, size_t n);

#endif
