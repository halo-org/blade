#include "frontkeys.h"

/* Count the bytes through the highest changed bit. Only those low bytes
   follow the shared-prefix length, most significant byte first. */
uint64_t frontkeys_sample(uint64_t h, unsigned seed, unsigned width, unsigned stride) {
    check(seed < 64 && width >= 2 && width <= 8 && stride <= 1025, "front key limits");
    uint8_t wire[288];
    uint64_t keys[32], previous = 0;
    unsigned used = 0;
    uint64_t high = UINT64_C(0x0101010101010000) * (seed + 1);
    high &= UINT64_MAX >> (64 - 8*width);
    for (unsigned i = 0; i < 32; ++i) {
        keys[i] = high | (seed*257 + i*stride);
        uint64_t diff = keys[i] ^ previous;
        unsigned suffix = 0;
        for (; diff; diff >>= 8) ++suffix;
        if (!i) suffix = width;
        wire[used++] = (uint8_t)(width - suffix);
        while (suffix) {
            --suffix;
            wire[used++] = (uint8_t)(keys[i] >> (8*suffix));
        }
        previous = keys[i];
    }
    h = fold(h, used);
    for (unsigned i = 0; i < used; ++i) h = fold(h, wire[i]);
    uint8_t bytes[8] = {0};
    unsigned pos = 0;
    for (unsigned i = 0; i < 32; ++i) {
        check(pos < used, "front key header");
        unsigned prefix = wire[pos++];
        check(prefix <= width && width-prefix <= used-pos, "front key suffix");
        memcpy(bytes + prefix, wire + pos, width - prefix);
        pos += width - prefix;
        uint64_t value = 0;
        for (unsigned j = 0; j < width; ++j) value = value*256 + bytes[j];
        check(value == keys[i], "front key round trip");
        h = fold(h, value);
    }
    check(pos == used, "front key end");
    return h;
}
