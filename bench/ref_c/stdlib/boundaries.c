#include "wire.h"

/* Keep the byte count of the initial label sequence separate from the
   expanded size. Each pointer can only refer to a complete earlier name. */
size_t dns_expand(const uint8_t *src, size_t n, size_t at, uint8_t name[255], size_t *size) {
    size_t used = 0, consumed = 0, start = at;
    unsigned jumps = 0;
    *size = 0;
    while (at < n) {
        uint8_t tag = src[at++];
        if (tag >= 192) {
            if (at == n || ++jumps > 16) return 0;
            size_t target = (tag & 63u)*256 + src[at++];
            if (target < 12 || target >= start) return 0;
            if (!consumed) consumed = at - start;
            n = start;
            at = start = target;
        } else {
            if (tag > 63 || tag > n - at || used + 1 + tag > 255) return 0;
            name[used++] = tag;
            if (!tag) {
                *size = used;
                return consumed ? consumed : at - start;
            }
            memcpy(name + used, src + at, tag);
            used += tag;
            at += tag;
        }
    }
    return 0;
}

size_t dns_question(const uint8_t *name, size_t n, uint16_t type, uint8_t *out, size_t cap) {
    if (!n || n > 255 || cap < n + 4) return 0;
    size_t p = 0;
    while (p < n && name[p] && name[p] <= 63) p += name[p] + 1;
    if (p != n - 1 || name[p]) return 0;
    memcpy(out, name, n);
    out[n] = type >> 8;
    out[n+1] = (uint8_t)type;
    out[n+2] = 0;
    out[n+3] = 1;
    return n + 4;
}

static int digit(unsigned char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    return -1;
}

size_t decode_uri(const char *src, uint8_t *out, size_t cap) {
    uint8_t tmp[48];
    size_t used = 0;
    while (*src) {
        if (used == cap || used == sizeof tmp) return SIZE_MAX;
        unsigned char ch = *src++;
        if (ch == '%') {
            int hi = digit(*src++);
            if (hi < 0) return SIZE_MAX;
            int lo = digit(*src++);
            if (lo < 0) return SIZE_MAX;
            ch = (hi << 4) | lo;
        }
        tmp[used++] = ch;
    }
    memcpy(out, tmp, used);
    return used;
}

size_t csv_quote(const uint8_t *src, size_t n, int last, uint8_t *out, size_t cap) {
    size_t size = 3u + (last != 0);
    if (size > cap || n > cap - size) return 0;
    size += n;
    for (size_t i = 0; i < n; ++i) {
        if (src[i] == '"') {
            if (size == cap) return 0;
            ++size;
        }
    }
    size_t p = 0;
    out[p++] = '"';
    for (size_t i = 0; i < n; ++i) {
        out[p++] = src[i];
        if (src[i] == '"') out[p++] = '"';
    }
    out[p++] = '"';
    out[p++] = last ? 13 : 44;
    if (last) out[p++] = 10;
    return p;
}

size_t resp_array(int value, uint8_t *out, size_t cap) {
    int count = snprintf((char *)out, cap, "*3\r\n+ok\r\n:%d\r\n$6\r\nqueued\r\n", value);
    return count > 0 && (size_t)count < cap ? (size_t)count : 0;
}

size_t cbor_integer(unsigned major, uint64_t arg, uint8_t *out, size_t cap) {
    if (major > 1 || !cap) return 0;
    if (arg < 24) {
        out[0] = (major << 5) | arg;
        return 1;
    }
    unsigned width = 1, code = 24;
    while (width < 8 && (arg >> (8*width))) { width *= 2; ++code; }
    if (cap <= width) return 0;
    out[0] = (major << 5) | code;
    for (unsigned i = 0; i < width; ++i) out[width-i] = arg >> (8*i);
    return width + 1;
}
