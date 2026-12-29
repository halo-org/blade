#include "wraplines.h"

uint64_t wraplines_sample(uint64_t h, unsigned seed, unsigned n, unsigned columns) {
    static const char digits[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    uint8_t raw[191], wire[384], out[191];
    check(n && n <= sizeof raw && columns >= 4 && columns%4 == 0,
          "base64 line limits");
    for (unsigned i = 0; i < n; ++i) raw[i] = (uint8_t)(37*seed + 71*i + i/4);
    unsigned length = 0, col = 0;
    for (unsigned i = 0; i < n; i += 3) {
        unsigned x = (unsigned)raw[i] << 16;
        if (i+1 < n) x |= (unsigned)raw[i+1] << 8;
        if (i+2 < n) x |= raw[i+2];
        wire[length++] = digits[x >> 18];
        wire[length++] = digits[(x >> 12) & 63];
        wire[length++] = i+1 < n ? digits[(x >> 6) & 63] : '=';
        wire[length++] = i+2 < n ? digits[x & 63] : '=';
        col += 4;
        if (col == columns || i+3 >= n) {
            wire[length++] = 13;
            wire[length++] = 10;
            col = 0;
        }
    }
    h = fold(h, length);
    unsigned used = 0, bits = 0, acc = 0;
    for (unsigned i = 0; i < length; ++i) {
        unsigned ch = wire[i];
        h = fold(h, ch);
        if (ch == 13 || ch == 10 || ch == '=') continue;
        const char *digit = strchr(digits, (int)ch);
        check(digit && *digit, "base64 alphabet");
        acc = (acc << 6) | (unsigned)(digit-digits);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            check(used < n, "base64 decoded size");
            out[used++] = (uint8_t)(acc >> bits);
        }
    }
    check(used == n && !memcmp(raw, out, n), "wrapped base64 round trip");
    for (unsigned i = 0; i < n; ++i) h = fold(h, out[i]);
    return h;
}
