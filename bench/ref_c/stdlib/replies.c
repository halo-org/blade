#include "replies.h"

/* Format the complete status line and headers separately. Only commit the
   response if the destination can hold its body and terminator as well. */
size_t put_reply(uint8_t *out, size_t cap, unsigned status, const char *reason,
                 size_t width, const uint8_t *body, size_t n, int chunked) {
    if (status < 200 || status >= 600 || status == 204 || status == 205 || status == 304)
        return 0;
    for (size_t i = 0; i < width; ++i)
        if (reason[i] < ' ' || reason[i] > '~') return 0;
    char head[128];
    const char *pattern = chunked
        ? "HTTP/1.1 %u %.*s\r\nTransfer-Encoding: chunked\r\n\r\n%zx\r\n"
        : "HTTP/1.1 %u %.*s\r\nContent-Length: %zu\r\n\r\n";
    int bytes = snprintf(head, sizeof head, pattern, status, (int)width, reason, n);
    check(bytes > 0 && (size_t)bytes < sizeof head, "HTTP response header");
    const char *end = !chunked ? "" : n ? "\r\n0\r\n\r\n" : "\r\n";
    size_t total = bytes + n + strlen(end);
    if (total > cap) return 0;
    memcpy(out, head, bytes);
    memcpy(out+bytes, body, n);
    memcpy(out+bytes+n, end, strlen(end));
    return total;
}
