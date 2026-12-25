#include "s1.h"
#include <stdlib.h>

static const unsigned char delimiters[256] = {
    [' ']=1, ['\n']=1, ['\t']=1, ['\r']=1, ['(']=2, [')']=2
};
static inline bool space(unsigned char c) { return delimiters[c] == 1; }
static inline bool digit(unsigned c) { return c-'0' < 10; }
static inline bool letter(unsigned c) { return (c|32u)-'a' < 26 || c == '_'; }
static inline bool end(unsigned char c) { return delimiters[c] != 0; }

static inline unsigned identifier(const char *s, unsigned n, bool list) {
    if (!letter(*s) || (n == 3 && !memcmp(s,"nil",3))) return INVALID;
    if (n == 4 && !memcmp(s,"true",4)) return list ? INVALID : TRUE;
    if (n == 5 && !memcmp(s,"false",5)) return list ? INVALID : FALSE;
    for (unsigned j = 1; j < n; ++j) {
        unsigned c = (unsigned char)s[j];
        if (c == '.' || c == '-') {
            if (++j == n) return INVALID;
            c = (unsigned char)s[j];
        }
        if (!letter(c) && !digit(c)) return INVALID;
    }
    return list ? HEAD : NAME;
}

static inline unsigned atom(const char *s, unsigned n, bool list) {
    if (list) {
        unsigned k = n < 16 ? keyword(s,n) : HEAD;
        if (k != HEAD) return k;
    } else if (digit(*s)) {
        if (n > 1 && *s == '0') {
            if (s[1] != 'x' || n == 2) return INVALID;
            for (unsigned i = 2; i < n; ++i)
                if (!digit(s[i]) && (s[i]|32u)-'a' >= 6) return INVALID;
        } else for (unsigned i = 1; i < n; ++i) if (!digit(s[i])) return INVALID;
        return INTEGER;
    }
    return identifier(s,n,list);
}

/* One predictive action per fused token. Each frame saves a list node
 * and where to resume after the matching close. The table permits AXIOM
 * after IMPORT or another AXIOM, but the resume state of any ordinary
 * declaration accepts only more declarations or the module close.
 * State zero accepts EOF. */
bool parse(Tree *t, const char *src, size_t size) {
    if (size > S1_MAX_BYTES) return false;
    if (size/2+1 > t->capacity) {
        Node *pool = realloc(t->nodes, (size/2+1)*sizeof(Node));
        if (!pool) return false;
        t->nodes = pool;
        t->capacity = size/2+1;
    }
    struct Frame { uint32_t index, resume; } stack[S1_MAX_DEPTH];
    uint32_t depth = 0, i = 0, count = 0, flat = 0, state = 1, lists = 0;
    t->src = src;
    t->size = size;
    while (i < size) {
        unsigned char ch = src[i];
        if (space(ch)) { ++i; continue; }
        if (ch == ')') {
            if (!depth || !actions[state][CLOSE]) goto reject;
            ++i;
            struct Frame f = stack[--depth];
            Node *p = t->nodes+f.index;
            p->end = count;
            p->flat = ++flat - p->flat;
            state = f.resume;
            continue;
        }
        bool list = ch == '(';
        if (list) {
            ++i;
            while (i < size && space(src[i])) ++i;
        }
        uint32_t start = i, token;
        if (ch == '"') {
            ++i;
            while (i < size && src[i] != '"') {
                unsigned char c = src[i++];
                if (c < 32 || c > 126) goto reject;
                if (c == '\\') {
                    if (i == size || (src[i]!='n' && src[i]!='"' && src[i]!='\\')) goto reject;
                    ++i;
                }
            }
            if (i == size || (++i < size && !end(src[i]))) goto reject;
            token = BYTES;
        } else {
            while (i < size && !end(src[i])) ++i;
            if (start == i) goto reject;
            token = atom(src+start, i-start, list);
            if (token == INVALID || (t->core && token == VEC)) goto reject;
        }
        unsigned action = actions[state][token];
        if (!action || count == t->capacity) goto reject;
        state = action & 255;
        uint32_t len = i-start;
        ++flat; /* separator */
        t->nodes[count] = (Node){start, len, count+1, list ? flat : len, token};
        if (list) {
            if (depth == S1_MAX_DEPTH) goto reject;
            stack[depth++] = (struct Frame){count, state};
            state = action >> 8;
            ++lists;
        }
        flat += len + list;
        ++count;
    }
    t->tokens = count+2*lists;
    t->count = count;
    t->cursor = i;
    return !depth && !state;
reject:
    t->cursor = i;
    return false;
}
