#include "querybytes.h"

static uint64_t snapshot(uint64_t h, uint64_t result, const uint8_t out[32]) {
    h = fold(h, result);
    for (size_t i = 0; i < 32; ++i) h = fold(h, out[i]);
    return h;
}

uint64_t querybytes_sample(uint64_t h, unsigned seed, uint64_t n, uint64_t key) {
    static const char digits[] = "0123456789ABCDEF";
    static const char plain[] =
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._~";
    uint8_t raw[31], query[112], out[32];
    memset(query, 'a', key);
    size_t pos = key;
    query[pos++] = '=';
    for (size_t i = 0; i < n; ++i) {
        unsigned byte = i+1 == n ? 128+seed : (43*seed + 71*i) % 256;
        raw[i] = (uint8_t)byte;
        if (memchr(plain, byte, sizeof plain-1)) query[pos++] = (uint8_t)byte;
        else {
            query[pos++] = '%';
            query[pos++] = (uint8_t)digits[byte >> 4];
            query[pos++] = (uint8_t)digits[byte & 15];
        }
    }
    query[pos++] = '&';
    query[pos++] = 'z';
    for (size_t i = 0; i < pos; ++i) h = fold(h, query[i]);
    h = fold(fold(fold(h, key), key+1), pos-key-3);
    h = fold(fold(h, pos-1), 1);
    /* The forced high byte ends the first field with a triplet. Neither
       truncated spelling nor a short destination may publish a prefix. */
    memset(out, 165, sizeof out);
    for (unsigned i = 0; i < 3; ++i) h = snapshot(h, UINT64_MAX, out);
    memcpy(out, raw, n);
    return snapshot(h, n, out);
}
