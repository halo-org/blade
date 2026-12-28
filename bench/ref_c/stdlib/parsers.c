#include "reference.h"

/* One complete field. Require the delimiter expected by the caller. */
size_t csv_field(const uint8_t *s, size_t n, uint8_t out[128], size_t *written, int row) {
    size_t i = 0, used = 0;
    int quoted = n && s[0] == '"';
    if (quoted) ++i;
    while (i < n) {
        uint8_t c = s[i];
        if (!quoted && (c == ',' || c == '\r' || c == '\n')) break;
        ++i;
        if (c == '"') {
            if (!quoted) return 0;
            if (i == n || s[i] != '"') break;
            ++i;
        }
        if (used == 128) return 0;
        out[used++] = c;
    }
    *written = used;
    if (row) return n - i >= 2 && s[i] == '\r' && s[i+1] == '\n' ? i + 2 : 0;
    return i < n && s[i] == ',' ? i + 1 : 0;
}

static int digit(int c) { return c >= '0' && c <= '9'; }

size_t resp_bulk(const uint8_t *s, size_t n, size_t *start, size_t *bytes) {
    if (n < 6 || s[0] != '$' || !digit(s[1])) return 0;
    size_t pos = 1, len = 0;
    while (pos < n && digit(s[pos])) {
        len = len * 10 + (s[pos++] - '0');
        if (pos > 20 || len > 32768) return 0;
    }
    if (n - pos < 4 || len > n - pos - 4 || memcmp(s + pos, "\r\n", 2)) return 0;
    *start = pos + 2;
    *bytes = len;
    pos += 2 + len;
    return memcmp(s + pos, "\r\n", 2) ? 0 : pos + 2;
}

static size_t scalar(const uint8_t *s, size_t n) {
    unsigned a = *s;
    if (a < 128) return 1;
    if (a < 0xc2 || a > 0xf4) return 0;
    size_t k = a < 0xe0 ? 2 : a < 0xf0 ? 3 : 4;
    if (n < k) return 0;
    for (size_t i = 1; i < k; ++i) if ((s[i] & 0xc0) != 0x80) return 0;
    if ((a == 0xe0 && s[1] < 0xa0) || (a == 0xed && s[1] >= 0xa0) ||
        (a == 0xf0 && s[1] < 0x90) || (a == 0xf4 && s[1] >= 0x90)) return 0;
    return k;
}

size_t scalar_count(const uint8_t *s, size_t n) {
    size_t count = 0;
    for (size_t i = 0; i < n; ++count) {
        size_t k = scalar(s + i, n - i);
        if (!k) return SIZE_MAX;
        i += k;
    }
    return count;
}

/* JsonKind values, with offsets just past each token (before separators). */
enum kind { Array = 1, Object, EndArray, EndObject, Key, String, Number, True, False, Null };
struct reader {
    const uint8_t *s;
    size_t n, pos, events;
    uint64_t hash;
};

static void event(struct reader *r, enum kind kind) {
    r->hash = fold(r->hash, r->pos + 256 * kind);
    ++r->events;
}

static int peek(struct reader *r) { return r->pos == r->n ? -1 : r->s[r->pos]; }

static int take(struct reader *r, int c) {
    if (peek(r) != c) return 0;
    ++r->pos;
    return 1;
}

static void space(struct reader *r) {
    while (take(r, ' ') || take(r, '\n') || take(r, '\r') || take(r, '\t')) {}
}

static int hex4(struct reader *r) {
    int value = 0;
    for (int i = 0; i < 4; ++i) {
        int c = peek(r);
        if (digit(c)) value = value * 16 + c - '0';
        else if ((c | 32) >= 'a' && (c | 32) <= 'f') value = value * 16 + (c | 32) - 'a' + 10;
        else return -1;
        ++r->pos;
    }
    return value;
}

static int quoted(struct reader *r) {
    if (!take(r, '"')) return 0;
    while (!take(r, '"')) {
        if (peek(r) < 32) return 0;
        if (!take(r, '\\')) {
            size_t k = scalar(r->s + r->pos, r->n - r->pos);
            if (!k) return 0;
            r->pos += k;
        } else if (take(r, 'u')) {
            int hi = hex4(r);
            if (hi < 0 || (hi >= 0xdc00 && hi < 0xe000)) return 0;
            if (hi >= 0xd800 && hi < 0xdc00) {
                if (!take(r, '\\') || !take(r, 'u')) return 0;
                int lo = hex4(r);
                if (lo < 0xdc00 || lo >= 0xe000) return 0;
            }
        } else {
            if (peek(r) <= 0 || !strchr("\"\\/bfnrt", peek(r))) return 0;
            ++r->pos;
        }
    }
    return 1;
}

static int digits(struct reader *r) {
    size_t start = r->pos;
    while (digit(peek(r))) ++r->pos;
    return r->pos > start;
}

static int value(struct reader *r, unsigned depth) {
    space(r);
    int c = peek(r);
    if (c == '[' || c == '{') {
        if (depth == 64) return 0;
        int object = c == '{', end = object ? '}' : ']';
        ++r->pos;
        event(r, object ? Object : Array);
        space(r);
        if (peek(r) != end) {
            do {
                if (object) {
                    space(r);
                    if (!quoted(r)) return 0;
                    event(r, Key);
                    space(r);
                    if (!take(r, ':')) return 0;
                }
                if (!value(r, depth + 1)) return 0;
                space(r);
            } while (take(r, ','));
        }
        if (!take(r, end)) return 0;
        event(r, object ? EndObject : EndArray);
    } else if (c == '"') {
        if (!quoted(r)) return 0;
        event(r, String);
    } else if (c == 'n' || c == 't' || c == 'f') {
        const char *word = c == 'n' ? "null" : c == 't' ? "true" : "false";
        while (*word) if (!take(r, *word++)) return 0;
        event(r, c == 'n' ? Null : c == 't' ? True : False);
    } else {
        take(r, '-');
        if (!take(r, '0') && !digits(r)) return 0;
        if (take(r, '.') && !digits(r)) return 0;
        if (take(r, 'e') || take(r, 'E')) {
            if (!take(r, '-')) take(r, '+');
            if (!digits(r)) return 0;
        }
        event(r, Number);
    }
    return 1;
}

size_t json_events(const uint8_t *s, size_t n, uint64_t *hash) {
    struct reader r = {s, n, 0, 0, *hash};
    if (!value(&r, 0)) return 0;
    space(&r);
    if (r.pos != n) return 0;
    *hash = r.hash;
    return r.events;
}
