#include "octets.h"

/* Decode a complete scalar before checking the shortest encoding and the
   Unicode range. On error both the width and the code point are zero. */
size_t read_scalar(const uint8_t *s, size_t n, size_t offset, uint32_t *value) {
    static const uint32_t minimum[] = {0, 0, 0x80, 0x800, 0x10000};
    *value = 0;
    if (offset >= n) return 0;
    unsigned lead = s[offset];
    size_t width;
    if (lead < 0x80) width = 1;
    else if ((lead & 0xe0) == 0xc0) width = 2;
    else if ((lead & 0xf0) == 0xe0) width = 3;
    else if ((lead & 0xf8) == 0xf0) width = 4;
    else return 0;
    if (width > n-offset) return 0;
    uint32_t code = width == 1 ? lead : lead & (127u >> width);
    for (size_t j = 1; j < width; ++j) {
        unsigned c = s[offset+j];
        if (c < 128 || c > 191) return 0;
        code = 64*code + (c-128);
    }
    if (code < minimum[width] || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff)) return 0;
    *value = code;
    return width;
}

int compare_bytes(const uint8_t *a, size_t n, const uint8_t *b, size_t m) {
    for (size_t i = 0; i < n && i < m; ++i) if (a[i] != b[i]) return a[i] - b[i];
    return (int)n - (int)m;
}

int affix(const uint8_t *s, size_t n, const uint8_t *pattern, size_t m, int suffix) {
    return n >= m && !memcmp(s + (suffix ? n-m : 0), pattern, m);
}

size_t locate_byte(const uint8_t *s, size_t n, uint8_t key, int reverse) {
    if (reverse) {
        for (size_t i = n; i; --i) if (s[i-1] == key) return i-1;
        return n;
    }
    const uint8_t *p = memchr(s, key, n);
    return p ? (size_t)(p-s) : n;
}

size_t count_byte(const uint8_t *s, size_t n, uint8_t key) {
    size_t count = 0;
    for (size_t i = 0; i < n; ++i) count += s[i] == key;
    return count;
}

size_t copy_bytes(uint8_t *out, size_t capacity, const uint8_t *s, size_t n) {
    if (n > capacity || n > 4096) return 0;
    memmove(out, s, n);
    return n;
}
