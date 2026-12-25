#include "parse.h"
#include <immintrin.h>

/* T45's byte masks, instantiated for baseline SSE2 and AVX2. */
#ifdef __AVX2__
typedef __m256i V;
#define PARSE avx2
#define OP(x) _mm256_##x
#define OR(a,b) _mm256_or_si256(a,b)
#define LOAD(p) _mm256_loadu_si256((const V *)(p))
#else
typedef __m128i V;
#define PARSE sse2
#define OP(x) _mm_##x
#define OR(a,b) _mm_or_si128(a,b)
#define LOAD(p) _mm_loadu_si128((const V *)(p))
#endif
#define BYTE(c) OP(set1_epi8)((char)(c))
#define EQ(x,c) OP(cmpeq_epi8)(x, BYTE(c))
#define MASK(x) ((uint32_t)OP(movemask_epi8)(x))
#define PAIR(x,y) (MASK(x) | ((uint64_t)MASK(y) << sizeof(V)))

static inline V spaces(V x) {
    return OR(OR(EQ(x, ' '), EQ(x, '\n')), OR(EQ(x, '\r'), EQ(x, '\t')));
}

static inline V between(V x, int lo, int hi) {
    V shifted = OP(add_epi8)(x, BYTE(128 - lo));
    return OP(cmpgt_epi8)(BYTE(hi - lo - 127), shifted);
}

static inline V ordinary(V x) {
    V alpha = between(OR(x, BYTE(32)), 'a', 'z');
    return OR(OR(alpha, EQ(x,'_')), between(x, '0', '9'));
}

/* A window starts on a token boundary. Fuse '(' with its adjacent head,
 * and map every maximal word to a pair of start/stop bits. Leave the
 * final incomplete word for the next window, including its opener. */
bool PARSE(Arena *a, const uint8_t *s, size_t n) {
    enum { WIDTH = 2 * sizeof(V) };
    const uint64_t valid = UINT64_MAX >> (64 - WIDTH);
    Parser parser;
    Parser *p = &parser;
    if (!start(p, a, s, n)) return false;
    while (p->i + WIDTH + 7 <= n) { /* 7 extra readable bytes for keyword */
        unsigned off = p->i;
        const uint8_t *b = s + off;
        V x = LOAD(b), y = LOAD(b + sizeof(V));
        uint64_t open = PAIR(EQ(x,'('), EQ(y,'('));
        uint64_t close = PAIR(EQ(x,')'), EQ(y,')'));
        uint64_t gaps = PAIR(spaces(x), spaces(y));
        uint64_t words = valid & ~(open | close | gaps);
        uint64_t heads = (open << 1) & valid;
        uint64_t quotes = PAIR(EQ(x,'"'), EQ(y,'"'));
        uint64_t events = (words & ~(words << 1)) | close;
        uint64_t stops = (words << 1) & ~words & valid;
        uint64_t special = ~PAIR(ordinary(x), ordinary(y));
        uint64_t boundaries = (open | close | gaps);
        if (quotes || (heads & ~words) || !(boundaries & ~UINT64_C(1))) {
            if (!scan(p, off + WIDTH)) return finish(p, false);
            continue;
        }
        unsigned last = 63u - __builtin_clzll(boundaries);
        unsigned consume = last + 1 - ((open >> last) & 1);
        events &= UINT64_MAX >> (63 - last);
        while (events) {
            unsigned at = __builtin_ctzll(events);
            uint64_t bit = UINT64_C(1) << at;
            events &= events - 1;
            if (close & bit) {
                if (!close_form(p, off + at)) {
                    p->i = off + at;
                    return finish(p, false);
                }
                continue;
            }
            unsigned stop = __builtin_ctzll(stops);
            stops &= stops - 1;
            unsigned len = stop - at;
            const uint8_t *text = b + at;
            unsigned token;
            if (heads & bit) {
                uint64_t bits;
                memcpy(&bits, text, sizeof bits);
                token = keyword(text, len, bits);
                if (token == HEAD && (digit(*text) || (special & ((UINT64_C(1)<<stop)-bit))))
                    token = checked_atom(text, len, true);
                if (!emit(p, off + at - 1, off + stop, token, true)) {
                    p->i = off + at - 1;
                    return finish(p, false);
                }
            } else {
                if (digit(*text)) token = len == 1 ? INTEGER : checked_atom(text, len, false);
                else if (special & ((UINT64_C(1)<<stop)-bit)) token = checked_atom(text, len, false);
                else token = name_tag(text, len);
                if (!emit(p, off + at, off + stop, token, false)) {
                    p->i = off + at;
                    return finish(p, false);
                }
            }
        }
        p->i = off + consume;
    }
    return finish(p, scan(p, n));
}
