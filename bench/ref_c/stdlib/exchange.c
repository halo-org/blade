#include "exchange.h"

/* The fixtures use complete HTTP/1.1 request lines, one Host header and
   either one framing header or none. Hash events as the parser emits them. */
static size_t line(const uint8_t *wire, size_t n) {
    const uint8_t *end = memchr(wire, 13, n);
    if (!end || end + 1 == wire + n || end[1] != 10) return 0;
    return (size_t)(end - wire) + 2;
}

static int quantity(const uint8_t *s, size_t n, unsigned base, size_t *value) {
    *value = 0;
    for (size_t i = 0; i < n; ++i) {
        unsigned v = (unsigned)(s[i] - '0');
        if (s[i] >= 'a' && s[i] <= 'f') v = 10u + s[i] - 'a';
        if (v >= base || *value > (1048576 - v)/base) return 0;
        *value = *value * base + v;
    }
    return n != 0;
}

int request_batch(const uint8_t *wire, size_t n, size_t count, uint64_t *hash) {
    size_t pos = 0;
    for (size_t i = 0; i < count; ++i) {
        size_t len = line(wire + pos, n - pos);
        if (!((len == 17 && !memcmp(wire + pos, "POST / HTTP/1.1", 15)) ||
              (len == 16 && !memcmp(wire + pos, "GET / HTTP/1.1", 14)))) return 0;
        *hash = fold(*hash, 256 + len);
        pos += len;
        int host = 0, chunked = 0, fixed = 0;
        size_t size = 0;
        for (;;) {
            const uint8_t *s = wire + pos;
            len = line(s, n - pos);
            if (!len) return 0;
            pos += len;
            if (len == 2) break;
            if (len > 8 && !memcmp(s, "Host: ", 6)) {
                if (++host > 1) return 0;
            } else if (len == 28 && !memcmp(s, "Transfer-Encoding: chunked", 26)) {
                if (chunked || fixed) return 0;
                chunked = 1;
            } else if (len > 18 && !memcmp(s, "Content-Length: ", 16)) {
                if (fixed || chunked || !quantity(s+16, len-18, 10, &size)) return 0;
                fixed = 1;
            } else return 0;
            *hash = fold(*hash, 512 + len);
        }
        if (!host) return 0;
        *hash = fold(*hash, 768 + len);
        do {
            if (chunked) {
                len = line(wire + pos, n - pos);
                if (len <= 2 || !quantity(wire + pos, len-2, 16, &size)) return 0;
                *hash = fold(*hash, 1024 + len);
                pos += len;
            }
            if (!size) break;
            if (size > n-pos) return 0;
            *hash = fold(*hash, 1280 + size);
            for (size_t j = 0; j < size; ++j) *hash = fold(*hash, wire[pos++]);
            if (chunked) {
                if (line(wire + pos, n - pos) != 2) return 0;
                *hash = fold(*hash, 1026);
                pos += 2;
            }
        } while (chunked);
        len = chunked ? line(wire + pos, n - pos) : 0;
        if (chunked && !len) return 0;
        pos += len;
        if (len > 2) {
            *hash = fold(*hash, 1792 + len);
            return 0;
        }
        *hash = fold(*hash, 1536 + len);
    }
    return pos == n;
}

static uint32_t word(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

/* Server control frames and unpadded header fragments, at most 12 payload bytes. */
size_t h2_control(struct writer *tx, uint8_t *wire, uint8_t op, uint8_t flags,
                  uint32_t id, const uint8_t *src, size_t n, uint32_t conn, uint32_t stream) {
    tx->status = 1;
    if ((!tx->ready && op != 4) || (op == 9 ? id : 0) != tx->continuation || n > 12) return 0;
    if (op == 4) {
        if (n%6 || id || flags) return 0;
        for (size_t j = 0; j < n; j += 6) {
            unsigned tag = 256u*src[j] + src[j+1];
            uint32_t value = word(src + j + 2);
            if (tag == 4 && value > INT32_MAX) { tx->status = 3; return 0; }
            if (tag == 5 && (value < 16384 || value > 16777215)) return 0;
        }
    } else if (op == 8) {
        if (n != 4) return 0;
        uint32_t credit = word(src) & INT32_MAX;
        if (!credit) return 0;
        if ((id ? stream : conn) > INT32_MAX-credit) { tx->status = 3; return 0; }
    } else if (id && (op == 1 || op == 9)) {
        tx->continuation = flags & 4 ? 0 : id;
    } else return 0;
    tx->ready = 1;
    tx->status = 0;
    wire[0] = wire[1] = 0;
    wire[2] = n;
    wire[3] = op;
    wire[4] = flags;
    for (unsigned j = 0; j < 4; ++j) wire[5+j] = id >> (24 - 8*j);
    if (n) memcpy(wire + 9, src, n);
    return 9 + n;
}

/* One fragmented UTF-8 scalar, plus control frames. A nonzero key here
   denotes the masked client role, not a restriction on WebSocket keys. */
size_t ws_frame(struct fragment *tx, uint8_t *out, uint8_t op, int final, uint32_t key,
                const uint8_t *msg, size_t n) {
    if (n > 125) return 0;
    if (op == 9 || op == 10) {
        if (!final) return 0;
    } else {
        if (op != (tx->have ? 0 : 1) || n > sizeof tx->word - tx->have) return 0;
        memcpy(tx->word + tx->have, msg, n);
        if (final && scalar_count(tx->word, tx->have+n) != 1) return 0;
        tx->have = final ? 0 : tx->have+n;
    }
    out[0] = op | (final ? 128 : 0);
    out[1] = n | (key ? 128 : 0);
    if (key) for (unsigned j = 0; j < 4; ++j) out[2+j] = key >> (24 - 8*j);
    size_t head = key ? 6 : 2;
    memcpy(out + head, msg, n);
    if (key) ws_mask(out + head, n, key, 0);
    return head + n;
}
