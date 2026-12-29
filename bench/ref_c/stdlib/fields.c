#include "fields.h"

static int printable(unsigned c) { return c == 10 || c == 13 || (c >= 32 && c <= 126); }

size_t field_size(const uint8_t *src, size_t n, int last) {
    size_t bytes = n + 3 + last;
    for (size_t i = 0; i < n; ++i) {
        if (!printable(src[i])) return 0;
        bytes += src[i] == 34;
    }
    return bytes;
}

size_t put_field(uint8_t *dst, size_t cap, const uint8_t *src, size_t n, int last) {
    size_t need = field_size(src, n, last);
    if (!need || need > cap) return 0;
    *dst++ = 34;
    for (size_t i = 0; i < n; ++i) {
        *dst++ = src[i];
        if (src[i] == 34) *dst++ = 34;
    }
    *dst++ = 34;
    *dst++ = last ? 13 : 44;
    if (last) *dst = 10;
    return need;
}

/* Hold a closing quote across calls until the next byte decides whether
   it terminates the field or escapes a second quote. A full buffer must
   leave the first unwritten byte available to the next call. */
struct field next_field(struct csv_in *r, const uint8_t *src, size_t n,
                        uint8_t *dst, size_t cap, int final) {
    enum { more, space, field_end, row, end, malformed };
    size_t i = 0, used = 0;
    if (r->bad) return (struct field){0, 0, malformed};
    for (; i < n; ++i) {
        unsigned c = src[i];
        if (!printable(c) || (r->cr && c != 10)) goto fail;
        if (r->quoted && c == 34) {
            r->quoted = 0;
            r->after_quote = 1;
            continue;
        }
        if (!r->quoted) {
            if (c == 13) { r->cr = 1; continue; }
            if (c == 10 || c == ',') {
                *r = (struct csv_in){.pending = c == ','};
                return (struct field){i+1, used, c == ',' ? field_end : row};
            }
            if (c == 34 && !r->after_quote) {
                if (r->pending == 2) goto fail;
                r->quoted = 1;
                r->pending = 2;
                continue;
            }
            if (r->after_quote && c != 34) goto fail;
        }
        if (used == cap) return (struct field){i, used, space};
        if (r->after_quote) { r->after_quote = 0; r->quoted = 1; }
        dst[used++] = c;
        r->pending = 2;
    }
    if (!final) return (struct field){i, used, more};
    if (r->quoted || r->cr) goto fail;
    unsigned kind = r->pending ? row : end;
    *r = (struct csv_in){0};
    return (struct field){i, used, kind};
fail:
    r->bad = 1;
    return (struct field){i, used, malformed};
}
