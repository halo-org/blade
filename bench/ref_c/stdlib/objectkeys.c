#include "objectkeys.h"

/* Build the spelling and its leading comma independently of the write
   window. Each attempt must fit the separator and the whole token. */
static unsigned member(uint8_t key[40], unsigned n, unsigned escape, unsigned seed) {
    static const char digits[] = "0123456789abcdef";
    key[0] = ',';
    key[1] = '"';
    unsigned end = 2;
    for (unsigned i = 0; i < n; ++i) {
        if (i == seed%n) {
            key[end++] = 92;
            if (escape < 32) {
                memcpy(key+end, "u00", 3);
                end += 3;
                key[end++] = digits[escape/16];
                key[end++] = digits[escape%16];
            } else key[end++] = escape;
        } else key[end++] = 'a' + (i+seed)%26;
    }
    key[end++] = '"';
    return end;
}

static unsigned emit(uint8_t *out, unsigned room, const uint8_t *text, unsigned n) {
    if (room < n) return 0;
    memcpy(out, text, n);
    return n;
}

static uint64_t snapshot(uint64_t h, const uint8_t out[64]) {
    for (unsigned i = 0; i < 64; ++i) h = fold(h, out[i]);
    return h;
}

uint64_t objectkeys_sample(uint64_t h, unsigned seed, unsigned n, unsigned escape) {
    uint8_t out[64], key[40];
    memset(out, 165, sizeof out);
    memcpy(out, "{\"i\":0", 6);
    unsigned count = member(key, n, escape, seed);
    unsigned used = emit(out+6, count-1, key, count);
    h = snapshot(fold(h, used), out);
    used = emit(out+6, count, key, count);
    h = fold(fold(h, used), 0); /* Cannot close the object before the value. */
    const char *value = seed%2 ? ":false" : ":true";
    unsigned width = strlen(value);
    uint8_t *tail = out + 6 + used;
    unsigned short_write = emit(tail, width-1, (const uint8_t *)value, width);
    h = snapshot(fold(h, short_write), out);
    unsigned stored = emit(tail, width, (const uint8_t *)value, width);
    tail[stored] = '}';
    return snapshot(fold(fold(fold(h, stored), 1), 1), out);
}
