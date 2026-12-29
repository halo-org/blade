#include "emission.h"

static const char *digits(const char *s) {
    return s + strspn(s, "0123456789");
}

static int number_ok(const char *s) {
    if (*s == '-') ++s;
    if (*s == '0') ++s;
    else if (digits(s) != s) s = digits(s);
    else return 0;
    if (*s == '.') {
        ++s;
        if (digits(s) == s) return 0;
        s = digits(s);
    }
    if (*s == 'e' || *s == 'E') {
        ++s;
        if (*s == '+' || *s == '-') ++s;
        if (digits(s) == s) return 0;
        s = digits(s);
    }
    return !*s;
}

size_t array_item(uint8_t *dst, size_t room, int comma, int numeric, const char *raw) {
    uint8_t bytes[128];
    size_t size = 0;
    if (comma) bytes[size++] = ',';
    if (numeric) {
        size_t len = strlen(raw);
        if (!number_ok(raw) || len > sizeof bytes - size) return 0;
        memcpy(bytes + size, raw, len);
        size += len;
    } else {
        static const char hex[] = "0123456789abcdef";
        bytes[size++] = '"';
        while (*raw) {
            unsigned char c = (unsigned char)*raw++;
            if (size + 7 > sizeof bytes) return 0;
            if (c < 32) {
                bytes[size++] = 92;
                bytes[size++] = 'u';
                bytes[size++] = '0';
                bytes[size++] = '0';
                bytes[size++] = hex[c >> 4];
                bytes[size++] = hex[c % 16];
            } else {
                if (c == '"' || c == 92) bytes[size++] = 92;
                bytes[size++] = c;
            }
        }
        bytes[size++] = '"';
    }
    if (size > room) return 0;
    memcpy(dst, bytes, size);
    return size;
}
