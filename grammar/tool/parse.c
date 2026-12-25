#include "s1.h"
#include "scan.h"
#include <stdlib.h>

static const unsigned char delimiters[256] = {
    [' ']=1, ['\n']=1, ['\t']=1, ['\r']=1, ['(']=2, [')']=2
};
static inline bool space(unsigned char c) { return delimiters[c] == 1; }
static inline bool digit(unsigned c) { return c-'0' < 10; }
static inline bool letter(unsigned c) { return (c|32u)-'a' < 26 || c == '_'; }
static inline bool end(unsigned char c) { return delimiters[c] != 0; }

static inline unsigned name_kind(const char *s, unsigned n, bool list) {
    if (*s == 'n' && n == 3 && !memcmp(s,"nil",3)) return INVALID;
    if (*s == 't' && n == 4 && !memcmp(s,"true",4)) return list ? INVALID : TRUE;
    if (*s == 'f' && n == 5 && !memcmp(s,"false",5)) return list ? INVALID : FALSE;
    return list ? HEAD : NAME;
}

static inline unsigned identifier(const char *s, unsigned n, bool list) {
    if (!letter(*s)) return INVALID;
    for (unsigned j = 1; j < n; ++j) {
        unsigned c = (unsigned char)s[j];
        if (c == '.' || c == '-') {
            if (++j == n) return INVALID;
            c = (unsigned char)s[j];
        }
        if (!letter(c) && !digit(c)) return INVALID;
    }
    return name_kind(s,n,list);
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

/* Every pair of atoms needs at least one separating byte (possibly a
 * parenthesis), so size/2 + 1 nodes suffice even for malformed prefixes.
 * List heads count as atoms. State zero accepts only EOF. */
typedef struct { uint32_t index, resume; } Frame;
typedef struct { uint32_t depth, count, flat, state, lists; } Progress;
typedef struct {
    Tree *t;
    Progress at;
    Frame stack[S1_MAX_DEPTH];
} Parser;

static inline bool close_form(Parser *p, Progress *at, Node *nodes) {
    if (!at->depth || !actions[at->state][CLOSE]) return false;
    Frame f = p->stack[--at->depth];
    Node *node = nodes + f.index;
    node->end = at->count;
    node->flat = ++at->flat - node->flat;
    at->state = f.resume;
    return true;
}

static inline bool push(Parser *p, Progress *at, Node *nodes, uint32_t pos,
                        uint32_t len, unsigned token, bool list) {
    if (token == INVALID || (list && p->t->core && token == VEC)) return false;
    unsigned action = actions[at->state][token];
    if (!action) return false;
    unsigned count = at->count;
    ++at->flat;
    if (list) {
        if (at->depth == S1_MAX_DEPTH) return false;
        p->stack[at->depth++] = (Frame){count,action & 255};
        at->state = action >> 8;
        ++at->lists;
    } else at->state = action;
    nodes[count] = (Node){pos,len,count+1,list ? at->flat : len,token};
    at->flat += len + list;
    ++at->count;
    return true;
}

static bool scalar(Parser *p, uint32_t until) {
    Tree *t = p->t;
    Node *nodes = t->nodes;
    const char *src = t->src;
    uint32_t i = t->cursor, size = t->size;
    while (i < until) {
        unsigned char ch = src[i];
        if (space(ch)) { ++i; continue; }
        if (ch == ')') {
            if (!close_form(p,&p->at,nodes)) goto reject;
            ++i;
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
        }
        if (!push(p,&p->at,nodes,start,i-start,token,list)) goto reject;
    }
    t->cursor = i;
    return true;
reject:
    t->cursor = i;
    return false;
}

#ifdef S1_X86
static inline unsigned head(const char *s, unsigned n, uint64_t unusual) {
    if (n > 7) return atom(s,n,true);
    uint64_t bits;
    memcpy(&bits,s,8);
    uint64_t key = (bits << (64-8*n)) | n;
    unsigned slot = key*S1_HEAD_MAGIC >> 56;
    if (fast_keys[slot].key == key) return fast_keys[slot].token;
    if (!(unusual & ((UINT64_C(1)<<n)-1)) && !digit(*s)) return name_kind(s,n,true);
    return identifier(s,n,true);
}

static inline unsigned leaf(const char *s, unsigned n, bool unusual) {
    if (digit(*s)) return atom(s,n,false);
    if (unusual) return identifier(s,n,false);
    return name_kind(s,n,false);
}

static bool blocks(Parser *p, Scanner scan) {
    Tree *t = p->t;
    Node *nodes = t->nodes;
    const char *src = t->src;
    uint32_t base = 0;
    /* Reserve eight readable bytes beyond the block for head's
     * unaligned little-endian key load. No caller padding required. */
    while (base + 72 <= t->size) {
        Masks m = scan(src + base);
        if (m.open & (m.delim >> 1)) goto slow;
        /* Fuse '(' with the following head. Each ')' is both start and end.
         * Bit 63 can only end a close: a word there may still continue. */
        uint64_t words = ~m.delim;
        uint64_t starts = (words & ((m.delim ^ m.open) << 1 | 1)) | m.close | m.open;
        uint64_t ends = (words & (m.delim >> 1)) | m.close;
        Progress at = p->at;
        while (ends) {
            unsigned a = __builtin_ctzll(starts);
            unsigned b = __builtin_ctzll(ends);
            starts &= starts - 1;
            ends &= ends - 1;
            char ch = src[base+a];
            if (ch == ')') {
                if (!close_form(p,&at,nodes)) { t->cursor = base+a; return false; }
            } else if (ch == '(') {
                unsigned token = head(src+base+a+1,b-a,m.unusual>>(a+1));
                if (!push(p,&at,nodes,base+a+1,b-a,token,true)) { t->cursor = base+b+1; return false; }
            } else {
                if (ch == '"') {
                    p->at = at;
                    base += a;
                    goto slow;
                }
                unsigned n = b-a+1;
                bool unusual = (m.unusual >> a) & ((UINT64_C(1)<<n)-1);
                unsigned token = leaf(src+base+a,n,unusual);
                if (!push(p,&at,nodes,base+a,n,token,false)) { t->cursor = base+b+1; return false; }
            }
        }
        p->at = at;
        /* Restart at a partial token. When even the first one does not
         * fit, let scalar consume complete tokens and make progress. */
        if (!starts) base += 64;
        else {
            unsigned a = __builtin_ctzll(starts);
            if (!a) goto slow;
            base += a;
        }
        continue;
slow:
        t->cursor = base;
        if (!scalar(p,base+64 <= t->size ? base+64 : t->size)) return false;
        base = t->cursor;
    }
    t->cursor = base;
    return scalar(p,t->size);
}
#endif

bool parse(Tree *t, const char *src, size_t size) {
    if (size > S1_MAX_BYTES) return false;
    if (size/2+1 > t->capacity) {
        Node *pool = realloc(t->nodes, (size/2+1)*sizeof(Node));
        if (!pool) return false;
        t->nodes = pool;
        t->capacity = size/2+1;
    }
    Parser p;
    p.at = (Progress){.state = 1};
    t->cursor = 0;
    p.t = t;
    t->src = src;
    t->size = size;
#ifdef S1_X86
    Scanner scan = __builtin_cpu_supports("sse2") ? sse2 : NULL;
#ifndef S1_SSE2
    if (__builtin_cpu_supports("avx2")) scan = avx2;
#endif
    if (scan ? !blocks(&p,scan) : !scalar(&p,size)) return false;
#else
    if (!scalar(&p,size)) return false;
#endif
    t->tokens = p.at.count+2*p.at.lists;
    t->count = p.at.count;
    return !p.at.depth && !p.at.state;
}
