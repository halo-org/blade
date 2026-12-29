#include "respin.h"

struct stream {
    const char *text;
    size_t pos, end, frame;
    uint64_t hash;
};

static int next(struct stream *s) {
    if (s->pos == s->end) return -1;
    return (unsigned char)s->text[s->pos++];
}

static int crlf(struct stream *s) {
    return next(s) == '\r' && next(s) == '\n';
}

/* Keep the magnitude unsigned, including the magnitude of INT64_MIN. */
static int number(struct stream *s, int type, uint64_t *bits) {
    int c = next(s), negative = c == '-';
    if (type != ':' && negative) {
        if (type != '*' && type != '$') return 0;
        *bits = UINT64_MAX;
        return next(s) == '1' && crlf(s);
    }
    if (negative || (type == ':' && c == '+')) c = next(s);
    uint64_t limit = type == ':' ? (uint64_t)INT64_MAX + negative
                   : type == '$' ? 32768 : 4096;
    uint64_t value = 0;
    unsigned digits = 0;
    while (c >= '0' && c <= '9') {
        unsigned digit = c - '0';
        if (++digits > 19 || value > (limit-digit)/10) return 0;
        value = value*10 + digit;
        c = next(s);
    }
    *bits = negative ? -value : value;
    return digits && c == '\r' && next(s) == '\n';
}

/* A recursive descent reports a container before visiting its children.
   Its final child closes every ancestor for which it was the last item. */
static int item(struct stream *s, unsigned depth, unsigned after) {
    int tag = next(s);
    size_t start = 0, size = 0;
    uint64_t value = 0, children = 0;
    switch (tag) {
    case '+': case '-':
        start = s->pos;
        while (s->pos < s->end && s->text[s->pos] != '\r' && s->text[s->pos] != '\n')
            ++s->pos;
        size = s->pos-start;
        if (!crlf(s)) return 0;
        break;
    case '#': {
        int c = next(s);
        if ((c != 't' && c != 'f') || !crlf(s)) return 0;
        value = c == 't';
        break;
    }
    case '_':
        if (!crlf(s)) return 0;
        break;
    case ':': case '$': case '*': case '%': case '~':
        if (!number(s, tag, &value)) return 0;
        if (tag == ':' || value == UINT64_MAX) break;
        if (tag == '$') {
            if (value > s->end-s->pos) {
                s->pos = s->end;
                return 0;
            }
            start = s->pos;
            size = value;
            value = 0;
            s->pos += size;
            if (!crlf(s)) return 0;
        } else {
            if (depth >= 16) return 0;
            children = tag == '%' ? value*2 : value;
        }
        break;
    default: return 0;
    }
    unsigned level = children ? depth+1 : after;
    size_t frame = level ? s->pos-s->frame : 0;
    uint64_t h = fold(fold(s->hash, tag), s->pos);
    h = fold(fold(fold(h, level), frame), value);
    h = fold(h, size);
    for (size_t i = 0; i < size; ++i) h = fold(h, (unsigned char)s->text[start+i]);
    s->hash = h;
    for (uint64_t i = 0; i < children; ++i)
        if (!item(s, depth+1, i+1 == children ? after : depth+1)) return 0;
    return 1;
}

uint64_t resp_prefix(uint64_t h, const char *text, size_t n) {
    struct stream s = {text, 0, n, 0, h};
    while (s.pos < n) {
        s.frame = s.pos;
        if (!item(&s, 0, 0)) return fold(fold(s.hash, 2), s.pos);
    }
    return fold(fold(s.hash, 1), s.pos);
}
