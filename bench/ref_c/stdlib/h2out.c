#include "h2out.h"

static uint32_t stream_id(const uint8_t *p) {
    return (uint32_t)(p[0]&127)<<24 | (uint32_t)p[1]<<16 | (uint32_t)p[2]<<8 | p[3];
}

/* Outbound frame profile. The only SETTINGS parameter sent is the maximum
   concurrent stream count. WINDOW_UPDATE has its own credit benchmark. */
struct sent_frame send_frame(struct h2_sender *s, uint8_t *out, size_t room,
                             uint8_t type, uint8_t flags, uint32_t stream,
                             const uint8_t *p, size_t n, int connection, int credit) {
    static const uint8_t preface[] = "PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n";
    static const struct { uint8_t flags, connection, min, max; } rule[] = {
        {9,0,0,255}, {45,0,0,255}, {0,0,5,5}, {0,0,4,4}, {1,1,0,6},
        {12,0,4,255}, {1,1,8,8}, {0,1,8,255}, {0,0,0,0}, {4,0,0,255}
    };
    const struct sent_frame protocol = {0,1}, flow = {0,3}, size = {0,6}, space = {0,17};
    if (n > 16384) return size;
    if (stream > INT32_MAX || (!s->started && type != 4)) return protocol;
    if (type == 9 ? s->pending != stream : s->pending != 0) return protocol;
    if (type < sizeof rule / sizeof *rule) {
        if (type == 8 || (stream == 0) != rule[type].connection) return protocol;
        flags &= rule[type].flags;
        if (n < rule[type].min || n > rule[type].max) return size;
    }
    if (type == 4) {
        if (n%6 || (n && flags)) return size;
        if ((!s->started && flags) || (n && (p[0] || p[1] != 3))) return protocol;
    }
    unsigned pad_field = (flags & 8) != 0;
    if (type == 0 || type == 1 || type == 5) {
        size_t skip = pad_field + (type == 5 ? 4 : (flags & 32) ? 5 : 0);
        if (skip > n) return size;
        if (type == 5) {
            uint32_t promised = stream_id(p+pad_field);
            if (s->client || !promised || promised%2) return protocol;
        }
        if (pad_field) {
            size_t padding = p[0];
            if (padding > n-skip) return protocol;
            for (size_t j = n-padding; j < n; ++j) if (p[j]) return protocol;
        }
        if (!type && n && (connection < (int)n || credit < (int)n)) return flow;
    }
    if (type == 7 && stream_id(p) > s->last) return protocol;
    size_t offset = s->client && !s->started ? sizeof preface-1 : 0;
    if (room < offset+9+n) return space;
    if (offset) memcpy(out, preface, offset);
    uint8_t *head = out+offset;
    for (unsigned j = 0; j < 3; ++j) head[2-j] = n>>(8*j);
    head[3] = type;
    head[4] = flags;
    for (unsigned j = 0; j < 4; ++j) head[8-j] = stream>>(8*j);
    if (n) memcpy(head+9, p, n);
    if (type == 5) head[9+pad_field] &= 127;
    if (type == 7) {
        head[9] &= 127;
        s->last = stream_id(p);
    }
    if (type == 1 || type == 5 || type == 9) s->pending = (flags & 4) ? 0 : stream;
    s->started = 1;
    return (struct sent_frame){offset+9+n,0};
}
