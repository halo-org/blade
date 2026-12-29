#include "continuations.h"

/* Emit the bytes in wire order directly to the checksum. A NULL key
   selects server framing. Mask indices start at zero on every frame. */
static uint64_t frame(uint64_t h, unsigned flags, unsigned seed,
                      unsigned n, const uint8_t *key) {
    h = fold(h, flags);
    h = fold(h, (key ? 128 : 0) | (n < 126 ? n : 126));
    if (n >= 126) {
        h = fold(h, n >> 8);
        h = fold(h, (uint8_t)n);
    }
    if (key) {
        for (unsigned j = 0; j < 4; ++j) h = fold(h, key[j]);
    }
    for (unsigned j = 0; j < n; ++j) {
        uint8_t byte = (uint8_t)(seed+37*j);
        h = fold(h, key ? byte ^ key[j%4] : byte);
    }
    return h;
}

uint64_t continuations_sample(uint64_t h, unsigned i, unsigned width,
                              unsigned server, unsigned control) {
    static const uint8_t first[] = {0x11, 0x33, 0x55, 0x77};
    static const uint8_t middle[] = {0xca, 0xfe, 0xd0, 0x0d};
    static const uint8_t last[] = {0xff, 0xdd, 0xbb, 0x99};
    h = frame(h, 2, i, width, server ? NULL : first);
    if (control) h = frame(h, 137, '!', 1, server ? NULL : middle);
    return frame(h, 128, i+37*width, width, server ? NULL : last);
}
