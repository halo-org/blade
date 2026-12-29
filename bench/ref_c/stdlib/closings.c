#include "closings.h"

/* The status takes precedence over malformed text. Extension negotiation
   (1010) is permitted only in a close sent by the client. */
uint64_t closings_sample(uint64_t h, unsigned seed, uint64_t base, uint64_t mode) {
    unsigned masked = mode & 1;
    unsigned code = (unsigned)base + seed%8;
    uint8_t body[] = {code >> 8, (uint8_t)code, 0xc2,
                      (mode & 2 ? 0x40 : 0x80) + seed%64};
    uint8_t mask[] = {0x12, 0x34, 0x56, (uint8_t)seed};
    unsigned n = masked ? 10 : 6, cut = (seed/8) % n;
    h = fold(fold(h, 0x88), masked ? 0x84 : 4);
    if (masked) for (unsigned i = 0; i < 4; ++i) h = fold(h, mask[i]);
    for (unsigned i = 0; i < 4; ++i) h = fold(h, body[i] ^ (masked ? mask[i] : 0));
    int allowed = (code >= 1000 && code < 1004) || (code >= 1007 && code < 1015) ||
                  (code >= 3000 && code < 5000);
    unsigned error = mode & 2 ? 1007 : 0;
    if (!allowed || (code == 1010 && !masked)) error = 1002;
    h = fold(fold(h, cut), n-cut);
    h = fold(fold(fold(h, error ? 15 : 8), error ? 0 : 4), error ? error : code);
    if (!error) for (unsigned i = 0; i < 4; ++i) h = fold(h, body[i]);
    return fold(fold(fold(h, error ? 15 : 16), error), error != 0);
}
