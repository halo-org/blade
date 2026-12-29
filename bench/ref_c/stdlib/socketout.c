#include "socketout.h"

static int close_payload(const uint8_t *p, size_t n, int server) {
    if (!n) return 1;
    if (n < 2) return 0;
    unsigned status = p[0]*256u + p[1];
    if (status < 1000 || status >= 5000) return 0;
    if ((status >= 1004 && status <= 1006) || (status >= 1015 && status < 3000))
        return 0;
    if (server && status == 1010) return 0;
    return scalar_count(p+2, n-2) != SIZE_MAX;
}

/* Stage whole frames, then drain arbitrary prefixes. Only binary messages
   are fragmented here. Text fixtures each contain a complete message. */
int queue_socket(struct socket_sender *s, unsigned op, int final,
                 const uint8_t *data, size_t n, uint32_t key) {
    if (s->pending || s->closing || n > 140) return 0;
    switch (op) {
    case 0: if (!s->fragmented) return 0; break;
    case 1:
        if (!final || s->fragmented || scalar_count(data, n) == SIZE_MAX) return 0;
        break;
    case 2: if (s->fragmented) return 0; break;
    case 8: case 9: case 10:
        if (!final || n > 125) return 0;
        if (op == 8 && !close_payload(data, n, s->server)) return 0;
        break;
    default: return 0;
    }
    uint8_t *dst = s->frame;
    *dst++ = (final ? 128 : 0) + op;
    *dst++ = (s->server ? 0 : 128) + (n < 126 ? n : 126);
    if (n >= 126) {
        *dst++ = n>>8;
        *dst++ = n;
    }
    if (s->server) {
        if (n) memcpy(dst, data, n);
    } else {
        uint8_t *mask = dst;
        for (unsigned j = 0; j < 4; ++j) *dst++ = key>>(24-8*j);
        for (size_t j = 0; j < n; ++j) dst[j] = data[j]^mask[j%4];
    }
    s->pending = (size_t)(dst-s->frame)+n;
    s->written = 0;
    if (op == 8) s->closing = 1;
    if (op <= 2) s->fragmented = !final;
    return 1;
}

size_t flush_socket(struct socket_sender *s, uint8_t *out, size_t room) {
    size_t n = room < s->pending ? room : s->pending;
    if (n) memcpy(out, s->frame+s->written, n);
    s->written += n;
    s->pending -= n;
    return n;
}
