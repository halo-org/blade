#ifndef BLADE_DIGEST_H
#define BLADE_DIGEST_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef struct { uint8_t bytes[32]; } Digest;
typedef struct {
    uint32_t state[8];
    uint64_t n;
    uint8_t block[64];
} SHA256;
void sha_init(SHA256 *s);
void sha_write(SHA256 *s, const void *data, size_t n);
Digest sha_finish(SHA256 *s);
Digest sha_bytes(const void *data, size_t n);
static inline bool same(Digest a, Digest b) { return !memcmp(a.bytes,b.bytes,32); }

#endif
