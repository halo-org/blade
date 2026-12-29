#include "respout.h"
#include <inttypes.h>

/* Each call consumes one subtree from a preorder sequence. Staging the
   complete wire image keeps incomplete replies out of the destination. */
struct reply {
    const struct reply_atom *next, *end;
    uint8_t bytes[128];
    size_t used;
};

static int append(struct reply *r, const void *src, size_t n) {
    if (n > sizeof r->bytes - r->used) return 0;
    if (n) memcpy(r->bytes+r->used, src, n);
    r->used += n;
    return 1;
}

static int subtree(struct reply *r, unsigned depth) {
    if (r->next == r->end) return 0;
    const struct reply_atom *v = r->next++;
    int64_t number = v->value;
    size_t children = 0;
    char digits[24];
    if (!append(r, &v->tag, 1)) return 0;
    if (v->length && v->tag != '+' && v->tag != '-' && v->tag != '$') return 0;
    switch (v->tag) {
    case '+': case '-':
        if (number || v->length > 32768) return 0;
        for (size_t i = 0; i < v->length; ++i)
            if (v->text[i] == '\r' || v->text[i] == '\n') return 0;
        return append(r, v->text, v->length) && append(r, "\r\n", 2);
    case '#':
        if (number != 0 && number != 1) return 0;
        return append(r, number ? "t\r\n" : "f\r\n", 3);
    case '_': return number == 0 && append(r, "\r\n", 2);
    case '$':
        if (number == -1 && !v->length) break;
        if (number || v->length > 32768) return 0;
        number = (int64_t)v->length;
        break;
    case '*': case '~': case '%':
        if (number == -1 && v->tag == '*') break;
        if (depth >= 16 || number < 0 || number > 4096) return 0;
        children = (size_t)number * (v->tag == '%' ? 2 : 1);
        break;
    case ':': break;
    default: return 0;
    }
    int n = snprintf(digits, sizeof digits, "%" PRId64 "\r\n", number);
    if (n < 0 || (size_t)n >= sizeof digits || !append(r, digits, (size_t)n)) return 0;
    if (v->tag == '$' && number >= 0)
        return append(r, v->text, v->length) && append(r, "\r\n", 2);
    for (size_t i = 0; i < children; ++i)
        if (!subtree(r, depth+1)) return 0;
    return 1;
}

size_t format_reply(const struct reply_atom *tree, size_t count, uint8_t *out, size_t room) {
    struct reply r = {.next = tree, .end = tree+count};
    if (!subtree(&r, 0) || r.next != r.end) return 0;
    if (room >= r.used) memcpy(out, r.bytes, r.used);
    return r.used;
}
