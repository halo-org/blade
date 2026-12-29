#include "encpads.h"

/* Read six bits at a time from a bit queue rather than grouping the
   input in triples. Unused bits in the last digit are zero. */
static void encode(const uint8_t *raw, size_t n, uint8_t *out) {
    static const char alphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    unsigned bits = 0, available = 0;
    size_t pos = 0;
    for (size_t i = 0; i < n; ++i) {
        bits = bits << 8 | raw[i];
        available += 8;
        while (available >= 6) {
            available -= 6;
            out[pos++] = (uint8_t)alphabet[(bits >> available) & 63];
        }
    }
    if (available) out[pos++] = (uint8_t)alphabet[(bits << (6-available)) & 63];
    while (pos % 4) out[pos++] = '=';
}

uint64_t encpads_sample(uint64_t h, unsigned seed, uint64_t n, uint64_t offset) {
    static const char hex[] = "0123456789abcdef";
    uint8_t raw[49], out[120];
    for (size_t i = 0; i < n; ++i) raw[i] = (uint8_t)(seed*11 + i*107);
    memset(out, 165, sizeof out);
    for (unsigned format = 0; format < 2; ++format) {
        /* Neither short nor oversized outputs are writable. */
        for (unsigned attempt = 0; attempt < 2; ++attempt) {
            h = fold(h, 0);
            for (size_t i = 0; i < sizeof out; ++i) h = fold(h, out[i]);
        }
        if (format) {
            for (size_t i = 0; i < n; ++i) {
                out[offset+2*i] = (uint8_t)hex[raw[i] >> 4];
                out[offset+2*i+1] = (uint8_t)hex[raw[i] & 15];
            }
        } else encode(raw, n, out+offset);
        h = fold(h, 1);
        for (size_t i = 0; i < sizeof out; ++i) h = fold(h, out[i]);
        h = fold(h, 1);
        for (size_t i = 0; i < n; ++i) h = fold(h, raw[i]);
    }
    return h;
}
