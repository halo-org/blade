#include "paths.h"

struct item next_query(const uint8_t *s, size_t n, size_t pos) {
    struct item result = {.next = n};
    if (pos >= n) return result;
    const uint8_t *amp = memchr(s + pos, '&', n-pos);
    size_t end = amp ? (size_t)(amp-s) : n;
    const uint8_t *eq = memchr(s + pos, '=', end-pos);
    size_t split = eq ? (size_t)(eq-s) : end;
    result.key = (struct part){pos, split-pos, 1};
    if (eq) result.value = (struct part){split+1, end-split-1, 1};
    if (amp) result.next = end+1;
    return result;
}

static int unreserved(unsigned c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_' || c == '~';
}

static unsigned digit(unsigned c) {
    if (c >= '0' && c <= '9') return c-'0';
    if (c >= 'A' && c <= 'F') return c-'A'+10;
    if (c >= 'a' && c <= 'f') return c-'a'+10;
    return 16;
}

size_t uri_escape(const uint8_t *s, size_t n, uint8_t *out, size_t cap) {
    static const char hex[] = "0123456789ABCDEF";
    size_t need = n;
    for (size_t i = 0; i < n; ++i) if (!unreserved(s[i])) need += 2;
    if (need > cap) return SIZE_MAX;
    for (size_t i = 0; i < n; ++i) {
        if (unreserved(s[i])) *out++ = s[i];
        else {
            *out++ = '%';
            *out++ = hex[s[i]/16];
            *out++ = hex[s[i]%16];
        }
    }
    return need;
}

size_t uri_unescape(const uint8_t *s, size_t n, uint8_t *out, size_t cap) {
    uint8_t tmp[256];
    size_t used = 0;
    for (size_t i = 0; i < n; ++i) {
        if (used >= cap || used == sizeof tmp) return SIZE_MAX;
        if (s[i] != '%') tmp[used++] = s[i];
        else {
            if (n-i < 3) return SIZE_MAX;
            unsigned hi = digit(s[i+1]), lo = digit(s[i+2]);
            if (hi == 16 || lo == 16) return SIZE_MAX;
            tmp[used++] = 16*hi+lo;
            i += 2;
        }
    }
    memcpy(out, tmp, used);
    return used;
}

/* Absolute paths with only unreserved escapes. Keep the start of each
   segment so a parent can undo a whole segment in constant time. */
size_t clean_path(const uint8_t *s, size_t n, uint8_t *out, size_t cap, int strict) {
    uint8_t decoded[64], buf[64];
    size_t stack[64], depth = 0, used = 0;
    if (n > sizeof buf || (n && *s != '/')) return SIZE_MAX;
    if (strict) {
        n = uri_unescape(s, n, decoded, sizeof decoded);
        if (n == SIZE_MAX) return SIZE_MAX;
        s = decoded;
    }
    for (size_t i = 0; i < n;) {
        size_t start = i++;
        while (i < n && s[i] != '/') ++i;
        size_t width = i-start;
        int dot = width == 2 && s[start+1] == '.';
        int parent = width == 3 && !memcmp(s+start, "/..", 3);
        if (dot || parent) {
            if (parent && depth) used = stack[--depth];
            else if (parent && strict) return SIZE_MAX;
            if (i == n) buf[used++] = '/';
        } else {
            if (strict && width == 1 && i != n) return SIZE_MAX;
            stack[depth++] = used;
            memcpy(buf+used, s+start, width);
            used += width;
        }
    }
    if (used > cap) return SIZE_MAX;
    memcpy(out, buf, used);
    return used;
}
