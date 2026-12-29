#include "hostdata.h"
#include <inttypes.h>

int host_path(const uint8_t *src, size_t n) {
    return n && n < 4096 && !memchr(src, 0, n);
}

size_t host_copy(const uint8_t *src, size_t n, uint8_t *dst, size_t room, int arg) {
    if (room > 4096) room = 4096;
    if (arg && n > room) return SIZE_MAX;
    if (n > room) n = room;
    memcpy(dst, src, n);
    return n;
}

size_t host_record(unsigned level, const uint8_t *tag, size_t n, uint64_t value,
                   uint8_t out[32]) {
    if (level > 3 || !n || n > 12) return 0;
    for (size_t j = 0; j < n; ++j)
        if (tag[j] < 33 || tag[j] > 126) return 0;
    char text[33];
    int written = snprintf(text, sizeof text, "%c %016" PRIx64 " %.*s%c",
                           "DIWE"[level], value, (int)n, (const char *)tag, 10);
    check(written == (int)n + 20, "log format");
    memcpy(out, text, (size_t)written);
    return (size_t)written;
}
