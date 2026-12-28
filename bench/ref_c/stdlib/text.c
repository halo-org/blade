#include "wire.h"

/* The profile accepts only minimal definite-length encodings and requires
   map keys to be strictly increasing in encoded byte order. */
static size_t item(const uint8_t *s, size_t n, unsigned depth) {
    if (!n) return 0;
    unsigned kind = s[0] >> 5, code = s[0] & 31;
    size_t pos = 1;
    uint64_t arg = code;
    if (code >= 24) {
        static const uint64_t minimum[] = {24, 256, 65536, UINT64_C(1) << 32};
        if (code > 27) return 0;
        size_t width = 1u << (code - 24);
        if (n <= width) return 0;
        arg = 0;
        for (size_t i = 0; i < width; ++i) arg = arg*256 + s[pos++];
        if (arg < minimum[code - 24]) return 0;
    }
    if (kind <= 1) return pos;
    if (kind <= 3) {
        if (arg > n - pos || (kind == 3 && scalar_count(s + pos, arg) == SIZE_MAX)) return 0;
        return pos + arg;
    }
    if (kind == 7) return arg >= 20 && arg <= 22 ? pos : 0;
    if (kind == 6 || depth >= 32 || arg > (n - pos)/(kind == 5 ? 2 : 1)) return 0;
    size_t previous = 0, width = 0;
    for (size_t i = 0; i < arg; ++i) {
        if (kind == 5) {
            size_t key = item(s + pos, n - pos, depth + 1);
            if (!key) return 0;
            if (width) {
                int cmp = memcmp(s + previous, s + pos, width < key ? width : key);
                if (cmp > 0 || (!cmp && width >= key)) return 0;
            }
            previous = pos;
            width = key;
            pos += key;
        }
        size_t used = item(s + pos, n - pos, depth + 1);
        if (!used) return 0;
        pos += used;
    }
    return pos;
}

int cbor_valid(const uint8_t *s, size_t n) {
    return n && n <= 1048576 && item(s, n, 0) == n;
}

struct sink { uint8_t *data; size_t cap, used; };

static int append(struct sink *out, const char *text) {
    size_t n = strlen(text);
    if (n > out->cap - out->used) return 0;
    memcpy(out->data + out->used, text, n);
    out->used += n;
    return 1;
}

static int escape(struct sink *out, const uint8_t *s, size_t n, int attr) {
    if (scalar_count(s, n) == SIZE_MAX) return 0;
    for (size_t i = 0; i < n; ++i) {
        const char *entity = NULL;
        switch (s[i]) {
        case '&': entity = "&amp;"; break;
        case '<': entity = "&lt;"; break;
        case '>': entity = "&gt;"; break;
        case '"': if (attr) entity = "&quot;"; break;
        case 39: if (attr) entity = "&#39;"; break;
        }
        if (entity) {
            if (!append(out, entity)) return 0;
        } else {
            if (out->used == out->cap) return 0;
            out->data[out->used++] = s[i];
        }
    }
    return 1;
}

size_t html_link(const char *href, const uint8_t *text, size_t n, uint8_t *out, size_t capacity) {
    struct sink dst = {out, capacity, 0};
    if (!append(&dst, "<a href=\"") || !escape(&dst, (const uint8_t *)href, strlen(href), 1) ||
        !append(&dst, "\">") || !escape(&dst, text, n, 0) || !append(&dst, "</a>")) return 0;
    return dst.used;
}

static int unreserved(unsigned c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
           c == '-' || c == '.' || c == '_' || c == '~';
}

static int hex(unsigned c) {
    if (c >= '0' && c <= '9') return c - '0';
    c |= 32;
    return c >= 'a' && c <= 'f' ? (int)(c - 'a' + 10) : -1;
}

static int decode(const uint8_t *in, size_t n, uint8_t *out, size_t *count, int path) {
    *count = 0;
    for (size_t i = 0; i < n; ++i) {
        unsigned c = in[i];
        if (c == '%') {
            if (n - i < 3) return 0;
            int high = hex(in[i+1]), low = hex(in[i+2]);
            i += 2;
            if (high < 0 || low < 0) return 0;
            c = high*16 + low;
            if (path && !unreserved(c)) return 0;
        }
        if (*count >= 128) return 0;
        out[(*count)++] = (uint8_t)c;
    }
    return 1;
}

/* Absolute HTTPS paths with an explicit decimal port. Decode unreserved
   escapes before resolving dot segments, then percent-encode and round trip. */
int uri_path(const char *text, struct uri *uri) {
    if (strncmp(text, "https://", 8)) return 0;
    const char *host = text + 8, *path = strchr(host, '/');
    if (!path) return 0;
    const char *at = memchr(host, '@', path - host);
    if (at) host = at + 1;
    const char *colon = memchr(host, ':', path - host);
    if (!colon || colon == host || colon + 1 == path) return 0;
    uri->port = 0;
    for (const char *p = colon + 1; p < path; ++p) {
        if (*p < '0' || *p > '9') return 0;
        uri->port = uri->port*10 + (unsigned)(*p - '0');
        if (uri->port > 65535) return 0;
    }
    uint8_t raw[128];
    size_t length;
    if (!decode((const uint8_t *)path, strcspn(path, "?#"), raw, &length, 1)) return 0;
    size_t used = 0;
    for (size_t i = 0; i < length;) {
        size_t start = i++;
        while (i < length && raw[i] != '/') ++i;
        if (i - start == 2 && raw[start+1] == '.') continue;
        if (i - start == 3 && raw[start+1] == '.' && raw[start+2] == '.') {
            if (!used) return 0;
            while (used && uri->path[--used] != '/') {}
        } else {
            memcpy(uri->path + used, raw + start, i - start);
            used += i - start;
        }
    }
    static const char digits[] = "0123456789ABCDEF";
    uri->used = 0;
    for (size_t i = 0; i < used; ++i) {
        unsigned c = uri->path[i];
        if (unreserved(c)) uri->encoded[uri->used++] = (uint8_t)c;
        else {
            uri->encoded[uri->used++] = '%';
            uri->encoded[uri->used++] = digits[c >> 4];
            uri->encoded[uri->used++] = digits[c & 15];
        }
    }
    return used && decode(uri->encoded, uri->used, uri->decoded, &uri->length, 0) &&
           used == uri->length;
}
