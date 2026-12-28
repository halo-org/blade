#include "reference.h"

/* Same last-position hash table and tag format as Compress.compress-block.
   Zero is a valid initial candidate, not an empty slot sentinel. */
size_t pack(const uint8_t *s, size_t n, uint8_t *out, size_t capacity) {
    if (n > UINT16_MAX || capacity < 2) return 0;
    out[0] = n;
    out[1] = n >> 8;
    uint16_t table[4096] = {0};
    size_t used = 2, run = 0;
    for (size_t pos = 0; pos < n;) {
        size_t prev = 0, len = 0;
        if (n - pos >= 4) {
            const uint8_t *p = s + pos;
            uint32_t key = p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
            unsigned slot = (key * 2654435761u) >> 20;
            prev = table[slot];
            table[slot] = pos;
            if (pos) {
                while (len < 131 && len < n - pos && s[prev + len] == s[pos + len]) ++len;
            }
        }
        if (len >= 4) {
            if (capacity - used < 3) return 0;
            out[used++] = len + 124;
            out[used++] = pos - prev;
            out[used++] = (pos - prev) >> 8;
            pos += len;
            run = 0;
        } else {
            if (capacity - used < 1u + (run == 0)) return 0;
            if (!run) ++used;
            out[used - 1 - run] = run;
            out[used++] = s[pos++];
            run = (run + 1) & 127;
        }
    }
    return used;
}

size_t unpack(const uint8_t *s, size_t n, uint8_t *out, size_t capacity) {
    if (n < 2) return SIZE_MAX;
    size_t size = s[0] | s[1] << 8, used = 0;
    if (size > capacity) return SIZE_MAX;
    for (size_t pos = 2; pos < n;) {
        unsigned tag = s[pos++];
        size_t len = (tag & 127) + (tag < 128 ? 1 : 4);
        if (len > size - used) return SIZE_MAX;
        if (tag < 128) {
            if (len > n - pos) return SIZE_MAX;
            memcpy(out + used, s + pos, len);
            pos += len;
        } else {
            if (n - pos < 2) return SIZE_MAX;
            size_t gap = s[pos] | s[pos + 1] << 8;
            if (!gap || gap > used) return SIZE_MAX;
            pos += 2;
            /* Overlap repeats the prefix rather than copying a snapshot. */
            for (size_t i = 0; i < len; ++i) out[used + i] = out[used + i - gap];
        }
        used += len;
    }
    return used == size ? used : SIZE_MAX;
}

static const char hex[] = "0123456789abcdef";
static const char b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static uint8_t unhex[256], un64[256];
static uint32_t ieee[256], castagnoli[256];

static uint32_t entry(uint32_t v, uint32_t poly) {
    for (int i = 0; i < 8; ++i) v = (v >> 1) ^ ((v & 1) ? poly : 0);
    return v;
}

void init_tables(void) {
    memset(unhex, 255, sizeof unhex);
    memset(un64, 255, sizeof un64);
    for (unsigned i = 0; i < 16; ++i) unhex[(unsigned)hex[i]] = i;
    for (unsigned i = 0; i < 64; ++i) un64[(unsigned)b64[i]] = i;
    for (unsigned i = 0; i < 256; ++i) {
        ieee[i] = entry(i, 0xedb88320);
        castagnoli[i] = entry(i, 0x82f63b78);
    }
}

static uint32_t crc(uint32_t v, const uint8_t *s, size_t n, const uint32_t table[256]) {
    for (size_t i = 0; i < n; ++i) v = table[(uint8_t)(v ^ s[i])] ^ (v >> 8);
    return v;
}

uint64_t crc32_ieee(const uint8_t *s, size_t n) { return ~crc(UINT32_MAX, s, n, ieee); }
uint64_t crc32c(const uint8_t *s, size_t n) { return ~crc(UINT32_MAX, s, n, castagnoli); }

uint32_t crc32c_update(uint32_t state, const uint8_t *s, size_t n) {
    return crc(state, s, n, castagnoli);
}

uint32_t adler_update(uint32_t state, const uint8_t *s, size_t n) {
    uint32_t a = state & 65535, b = state >> 16;
    while (n) {
        size_t chunk = n < 2048 ? n : 2048;
        for (size_t i = 0; i < chunk; ++i) {
            a += *s++;
            b += a;
        }
        a %= 65521;
        b %= 65521;
        n -= chunk;
    }
    return a | b << 16;
}

uint64_t adler32(const uint8_t *s, size_t n) { return adler_update(1, s, n); }

uint64_t fnv1a64(const uint8_t *s, size_t n) {
    uint64_t h = UINT64_C(14695981039346656037);
    for (size_t i = 0; i < n; ++i) h = fold(h, s[i]);
    return h;
}

int hex_encode(const uint8_t *s, size_t n, uint8_t *out, size_t size) {
    if (n > 196608 || 2 * n != size) return 0;
    for (size_t i = 0; i < n; ++i) {
        out[2*i] = hex[s[i] >> 4];
        out[2*i + 1] = hex[s[i] & 15];
    }
    return 1;
}

static int finish(uint8_t *out, size_t size, unsigned bad) {
    if (bad) memset(out, 0, size);
    return !bad;
}

int hex_decode(const uint8_t *s, size_t n, uint8_t *out, size_t size) {
    if (size > 196608 || 2 * size != n) return 0;
    unsigned bad = 0;
    for (size_t i = 0; i < size; ++i) {
        unsigned a = unhex[s[2*i]], b = unhex[s[2*i + 1]];
        bad |= (a | b) >> 4;
        out[i] = a << 4 | b;
    }
    return finish(out, size, bad);
}

int base64_encode(const uint8_t *s, size_t n, uint8_t *out, size_t size) {
    if (n > 196608 || (n + 2) / 3 * 4 != size) return 0;
    for (size_t i = 0; i < n; i += 3) {
        unsigned v = s[i] << 16;
        if (i + 1 < n) v |= s[i+1] << 8;
        if (i + 2 < n) v |= s[i+2];
        *out++ = b64[v >> 18];
        *out++ = b64[(v >> 12) & 63];
        *out++ = i + 1 < n ? b64[(v >> 6) & 63] : '=';
        *out++ = i + 2 < n ? b64[v & 63] : '=';
    }
    return 1;
}

int base64_decode(const uint8_t *s, size_t n, uint8_t *out, size_t size) {
    if (size > 196608 || (size + 2) / 3 * 4 != n) return 0;
    unsigned bad = 0;
    for (size_t i = 0; i < size; i += 3, s += 4) {
        unsigned a = un64[s[0]], b = un64[s[1]], c = un64[s[2]], d = un64[s[3]];
        if (i + 1 == size) {
            bad |= (s[2] != '=') | (b & 15);
            c = 0;
        }
        if (i + 2 >= size) {
            bad |= (s[3] != '=') | (c & 3);
            d = 0;
        }
        bad |= (a | b | c | d) >> 6;
        out[i] = a << 2 | b >> 4;
        if (i + 1 < size) out[i+1] = b << 4 | c >> 2;
        if (i + 2 < size) out[i+2] = c << 6 | d;
    }
    return finish(out, size, bad);
}
