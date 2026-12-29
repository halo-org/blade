#include "spans.h"
#include <ctype.h>

size_t span_search(const uint8_t *src, size_t n, const uint8_t *needle, size_t width) {
    if (!width) return 0;
    size_t pos = 0;
    while (width <= n-pos) {
        const uint8_t *hit = memchr(src+pos, *needle, n-pos-width+1);
        if (!hit) break;
        pos = hit-src;
        if (!memcmp(hit, needle, width)) return pos;
        ++pos;
    }
    return n;
}

size_t span_strip(const uint8_t *src, size_t n, size_t *offset) {
    size_t first = 0;
    while (first < n && isspace(src[first])) ++first;
    while (n > first && isspace(src[n-1])) --n;
    *offset = first;
    return n-first;
}
