#include "sxoffsets.h"

/* Each document contains one bare or quoted atom. A delimiter ends the
   atom without consuming the delimiter, so the caller offers it again. */
typedef struct {
    uint64_t pos, start;
    unsigned depth, pending, status;
} Reader;

static uint64_t feed(uint64_t h, Reader *r, const char *s, unsigned n, int final) {
    if (!r->status && n > UINT64_MAX-r->pos) r->status = 13;
    unsigned tag = r->status;
    for (unsigned i = 0; !tag && i < n; ++i) {
        char ch = s[i];
        if (ch == ')' && r->pending) {
            tag = r->pending;
            r->pending = 0;
            break;
        }
        if (!r->pending && ch != ' ') {
            r->start = r->pos;
            if (ch == '(') { tag = 1; ++r->depth; }
            else if (ch == ')') { tag = 2; --r->depth; }
            else r->pending = ch == '"' ? 4 : 3;
        }
        ++r->pos;
    }
    if (!tag && final) tag = r->status = 5;
    h = fold(fold(fold(fold(h, tag), r->pos), r->start), r->depth);
    if (tag && tag < 5) {
        h = fold(fold(h, r->start), r->pos);
        h = fold(h, r->depth - (tag == 1));
    }
    return h;
}

uint64_t sxoffsets_sample(uint64_t h, unsigned seed, unsigned width, unsigned extra) {
    unsigned n = width + seed%8;
    uint64_t start = UINT64_MAX - n - extra;
    Reader r = {start, start, 0, 0, 0};
    char atom[70];
    memset(atom, 'a' + seed%26, n);
    if (seed%2) atom[0] = atom[n-1] = '"';
    h = feed(h, &r, "(", 1, 0);
    h = feed(h, &r, atom, n, 0);
    h = feed(h, &r, ")", 1, 0);
    h = feed(h, &r, ")", 1, 0);
    h = feed(h, &r, " ", 1, 1);
    return feed(h, &r, "(", 1, 1);
}
