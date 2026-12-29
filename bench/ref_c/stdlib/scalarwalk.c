#include "scalarwalk.h"

/* Return the length of the shortest valid encoding. The value is zero
   for both a rejected prefix and an encoded NUL; width disambiguates. */
static size_t scalar(const uint8_t *s, size_t n, unsigned *value) {
    *value = 0;
    if (!n) return 0;
    if (*s < 0x80) {
        *value = *s;
        return 1;
    }
    size_t width = 0;
    for (unsigned bit = 128; bit && (*s & bit); bit /= 2) ++width;
    if (width < 2 || width > 4 || width > n) return 0;
    unsigned v = *s % (128u >> width);
    for (size_t i = 1; i < width; ++i) {
        if (s[i] / 64 != 2) return 0;
        v = v * 64 + s[i] % 64;
    }
    const unsigned minimum[] = {0, 0, 128, 2048, 65536};
    if (v < minimum[width] || v > 0x10ffff || (v >= 0xd800 && v < 0xe000)) return 0;
    *value = v;
    return width;
}

uint64_t scan_scalar_cuts(uint64_t h, const uint8_t *text, size_t n) {
for (size_t i = 0; i < n; ++i) h = fold(h, text[i]);
    size_t cursor = 0;
    uint64_t count = 0;
    for (size_t i = 0; i <= n; ++i) {
        unsigned value;
        size_t width = scalar(text+i, n-i, &value);
        h = fold(fold(h, value), width);
        if (i == cursor && width) {
            cursor += width;
            ++count;
        }
    }
    return fold(h, cursor == n ? count : UINT64_MAX);
}
