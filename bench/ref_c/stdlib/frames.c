/* Fixed HTTP methods and a single binary WebSocket message, as in http_ws.
   The output buffers, split points, payloads and mask offsets are variable. */
#include "wire.h"

size_t http_write(uint8_t *wire, size_t capacity, int response, int chunked,
                  const uint8_t *payload, size_t n) {
    const char *start = response ? "HTTP/1.1 200 OK\r\n" :
        "POST /v1/items HTTP/1.1\r\nHost: example.org\r\n";
    int count = snprintf((char *)wire, capacity, chunked ?
        "%sTransfer-Encoding: chunked\r\n\r\n%zx\r\n" :
        "%sContent-Length: %zu\r\n\r\n", start, n);
    if (count < 0 || (size_t)count >= capacity) return 0;
    size_t head = (size_t)count, tail = chunked ? (n ? 7 : 2) : 0;
    if (n > capacity - head || tail > capacity - head - n) return 0;
    memcpy(wire + head, payload, n);
    if (tail) memcpy(wire + head + n, n ? "\r\n0\r\n\r\n" : "\r\n", tail);
    return head + n + tail;
}

static uint32_t get32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static void put32(uint8_t *p, uint32_t word) {
    for (unsigned i = 0; i < 4; ++i) p[i] = word >> (24 - 8*i);
}

void ws_mask(uint8_t *data, size_t n, uint32_t key, size_t offset) {
    for (size_t i = 0; i < n; ++i) data[i] ^= key >> (24 - 8*((offset + i) & 3));
}

size_t ws_write(uint8_t *wire, size_t capacity, size_t offset, int server, uint32_t key,
                const uint8_t *data, size_t n) {
    if (n > 65535) return 0;
    uint8_t head[8] = {0x82, n < 126 ? n : 126, n >> 8, n};
    size_t size = n < 126 ? 2 : 4;
    if (!server) {
        head[1] |= 128;
        put32(head + size, key);
        size += 4;
    }
    if (offset >= size + n) return 0;
    size_t count = size + n - offset;
    if (count > capacity) count = capacity;
    size_t header = offset < size ? size - offset : 0;
    if (header > count) header = count;
    if (header) memcpy(wire, head + offset, header);
    if (count > header) {
        size_t at = offset + header - size;
        memcpy(wire + header, data + at, count - header);
        if (!server) ws_mask(wire + header, count - header, key, at);
    }
    return count;
}

size_t ws_text(const uint8_t *wire, size_t n, int masked, uint8_t *data, size_t capacity) {
    if (n < 2 || wire[0] != 0x81 || wire[1] >> 7 != masked) return 0;
    size_t bytes = wire[1] & 127, pos = 2;
    if (bytes == 127) return 0;
    if (bytes == 126) {
        if (n < 4) return 0;
        bytes = wire[2]*256u + wire[3];
        if (bytes < 126) return 0;
        pos += 2;
    }
    if (masked) pos += 4;
    if (pos > n || bytes != n - pos || bytes > capacity) return 0;
    memcpy(data, wire + pos, bytes);
    if (masked) ws_mask(data, bytes, get32(wire + pos - 4), 0);
    return scalar_count(data, bytes) == SIZE_MAX ? 0 : bytes;
}

/* The first SETTINGS frame is delivered with the client preface in one
   piece. Subsequent DATA and HEADERS frames can split at any octet. */
static const char preface[] = "PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n";

size_t h2_write(uint8_t *wire, size_t capacity, uint32_t stream, int headers,
                const uint8_t *data, size_t n) {
    size_t skip = stream ? 0 : sizeof preface - 1;
    if (stream >> 31 || (!stream && (headers || n)) || n > 16384 || capacity < skip + 9 + n)
        return 0;
    if (skip) memcpy(wire, preface, skip);
    uint8_t *p = wire + skip;
    put32(p, (uint32_t)(n << 8) | (stream ? (unsigned)headers : 4u));
    p[4] = headers ? 4 : 0;
    put32(p + 5, stream);
    if (n) memcpy(p + 9, data, n);
    return skip + 9 + n;
}

int h2_read(struct h2 *r, const uint8_t *wire, size_t n, uint8_t *out, size_t capacity) {
    if (r->needs_credit) return -1;
    if (!r->ready) {
        if (n != sizeof preface - 1 + 9 || memcmp(wire, preface, sizeof preface - 1)) return -1;
        wire += sizeof preface - 1;
        n -= sizeof preface - 1;
    }
    if (r->used < 9) {
        size_t take = 9 - r->used;
        if (take > n) take = n;
        memcpy(r->header + r->used, wire, take);
        r->used += take;
        if (r->used < 9) return 0;
        wire += take;
        n -= take;
        r->length = get32(r->header) >> 8;
        r->stream = get32(r->header + 5);
        uint8_t kind = r->header[3], flags = r->header[4];
        if (!r->ready) {
            if (kind != 4 || flags || r->stream || r->length) return -1;
            r->ready = 1;
        } else if (!r->stream || r->stream >> 31 || kind > 1 || flags != kind*4) return -1;
    }
    size_t pos = r->used - 9;
    if (r->length > capacity || r->length > 16384 || n > r->length - pos) return -1;
    if (n) memcpy(out + pos, wire, n);
    r->used += n;
    if (r->used < 9 + r->length) return 0;
    r->used = 0;
    r->needs_credit = r->header[3] == 0;
    return 1;
}

int h2_credit(struct h2 *r, size_t connection, size_t stream) {
    if (!r->needs_credit || connection < r->length || stream < r->length) return 0;
    r->needs_credit = 0;
    return 1;
}

/* Count the request line, each complete field, and the final empty line.
   This workload has a GET request without a body or transfer codings. */
int http_read(const uint8_t *wire, size_t n, uint64_t *hash) {
    size_t pos = 0;
    int host = 0;
    while (pos < n) {
        const uint8_t *line = wire + pos;
        const uint8_t *end = memchr(line, '\r', n - pos);
        if (!end || end + 1 == wire + n || end[1] != '\n') return 0;
        size_t len = end - line;
        if (len > 1024) return 0;
        *hash = fold(*hash, len + 2);
        if (!pos) {
            if (len < 14 || memcmp(line, "GET /", 5) || memcmp(end - 9, " HTTP/1.1", 9)) return 0;
            for (size_t i = 4; i < len - 9; ++i) if (line[i] < 33 || line[i] > 126) return 0;
        } else if (len) {
            const uint8_t *colon = memchr(line, ':', len);
            if (!colon || colon == line || colon + 1 == end) return 0;
            for (const uint8_t *p = line; p < colon; ++p)
                if ((*p < 'A' || *p > 'Z') && (*p < 'a' || *p > 'z') && *p != '-') return 0;
            for (const uint8_t *p = colon + 1; p < end; ++p) if (*p < 32 || *p > 126) return 0;
            if (colon - line == 4 && !memcmp(line, "Host", 4) && ++host > 1) return 0;
        } else return host && pos + 2 == n;
        pos += len + 2;
    }
    return 0;
}
