#include "numbers.h"

/* Keep signed results as unsigned bits so even the magnitude of INT64_MIN
   is representable. Width limits apply before discarding leading zeros. */
struct number read_number(const uint8_t *s, size_t n, enum notation kind) {
    struct number invalid = {0};
    unsigned base = kind == hexadecimal ? 16 : 10;
    size_t width = kind == hexadecimal ? 16 : kind == signed_decimal ? 19 : 20;
    int negative = kind == signed_decimal && n && *s == '-';
    if (negative) { ++s; --n; }
    if (!n || n > width) return invalid;
    uint64_t limit = kind == signed_decimal ? (uint64_t)INT64_MAX + negative : UINT64_MAX;
    uint64_t cutoff = limit / base, last = limit % base;
    uint64_t value = 0;
    for (size_t i = 0; i < n; ++i) {
        unsigned c = s[i], digit;
        if (c >= '0' && c <= '9') digit = c - '0';
        else if (base == 16 && c >= 'a' && c <= 'f') digit = 10 + c - 'a';
        else if (base == 16 && c >= 'A' && c <= 'F') digit = 10 + c - 'A';
        else return invalid;
        if (value > cutoff || (value == cutoff && digit > last)) return invalid;
        value = value * base + digit;
    }
    return (struct number){1, negative ? -value : value};
}

size_t write_number(uint8_t *out, size_t cap, uint64_t bits, enum notation kind) {
    uint8_t reversed[20];
    size_t n = 0;
    int negative = kind == signed_decimal && bits > INT64_MAX;
    uint64_t value = negative ? -bits : bits;
    do {
        if (kind == hexadecimal) {
            reversed[n++] = "0123456789abcdef"[value % 16];
            value /= 16;
        } else {
            reversed[n++] = '0' + value % 10;
            value /= 10;
        }
    } while (value);
    if (negative) reversed[n++] = '-';
    if (n > cap) return 0;
    for (size_t i = 0; i < n; ++i) out[i] = reversed[n-1-i];
    return n;
}
