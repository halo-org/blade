#include "scale.h"
#include <immintrin.h>
#include <stdlib.h>

/* Boundary masks fused with the canonical S1 predictive table. Both
   backends build the full preorder tree, including formatter widths.
   Reject tokens outside the fast subset. Only auto mode may fall back. */
#ifdef __AVX2__
#define SIMD_PARSE parse_avx2
typedef __m256i Vec;
#define V(x) _mm256_##x
#define LOAD(p) _mm256_loadu_si256((const Vec *)(p))
#define JOIN(x,y) _mm256_or_si256(x,y)
#else
#define SIMD_PARSE parse_sse2
typedef __m128i Vec;
#define V(x) _mm_##x
#define LOAD(p) _mm_loadu_si128((const Vec *)(p))
#define JOIN(x,y) _mm_or_si128(x,y)
#endif
#define BYTE(c) V(set1_epi8)((char)(c))
#define IS(x,c) V(cmpeq_epi8)(x,BYTE(c))
#define MASK(x) ((uint32_t)V(movemask_epi8)(x))
#define PAIR(a,b) (MASK(a) | ((uint64_t)MASK(b)<<sizeof(Vec)))

static inline Vec between(Vec x, int lo, int hi) {
    Vec offset=V(add_epi8)(x,BYTE(128-lo));
    return V(cmpgt_epi8)(BYTE(hi-lo-127),offset);
}
static inline Vec letters(Vec x) { return JOIN(between(JOIN(x,BYTE(32)),'a','z'),IS(x,'_')); }
static inline Vec space(Vec x) { return JOIN(IS(x,' '),IS(x,'\n')); }

int SIMD_PARSE(Tree *t, const char *source, size_t size) {
    if (size>S1_MAX_BYTES) return 0;
    if (size/2+1>t->capacity) {
        Node *nodes=realloc(t->nodes,(size/2+1)*sizeof *nodes);
        if (!nodes) return 0;
        t->nodes=nodes;
        t->capacity=(uint32_t)size/2+1;
    }
    struct Frame { unsigned node, resume; } stack[S1_MAX_DEPTH];
    unsigned state=1, depth=0, count=0, lists=0, flat=0;
    enum { W=2*sizeof(Vec) };
    const uint64_t valid=UINT64_MAX>>(64-W);
    for (unsigned offset=0; offset<size;) {
        const char *b=source+offset;
        char tail[W];
        if (size-offset<W) {
            memset(tail,' ',W);
            memcpy(tail,b,size-offset);
            b=tail;
        }
        Vec x=LOAD(b), y=LOAD(b+sizeof(Vec));
        uint64_t open=PAIR(IS(x,'('),IS(y,'('));
        uint64_t close=PAIR(IS(x,')'),IS(y,')'));
        uint64_t gap=open|close|PAIR(space(x),space(y));
        uint64_t word=valid & ~gap, heads=(open<<1)&valid;
        if (!(gap & ~UINT64_C(1)) || (heads & ~word)) return 0;
        unsigned last=63u-__builtin_clzll(gap);
        uint64_t events=(close | (word & ~(word<<1))) & (UINT64_MAX>>(63-last));
        uint64_t stops=(word<<1)&gap;
        uint64_t digits=PAIR(between(x,'0','9'),between(y,'0','9'));
        uint64_t ordinary=digits | PAIR(letters(x),letters(y));
        while (events) {
            unsigned at=__builtin_ctzll(events);
            uint64_t bit=UINT64_C(1)<<at;
            events&=events-1;
            if (close & bit) {
                if (!depth || !actions[state][CLOSE]) return 0;
                struct Frame frame=stack[--depth];
                Node *p=t->nodes+frame.node;
                p->end=count;
                p->flat=++flat-p->flat;
                state=frame.resume;
                continue;
            }
            if (!stops || count==t->capacity) return 0;
            unsigned end=__builtin_ctzll(stops);
            stops&=stops-1;
            unsigned len=end-at;
            const char *s=b+at;
            uint64_t span=(UINT64_C(1)<<end)-bit;
            int head=(heads & bit)!=0;
            unsigned token=head ? keyword(s,len) : NAME;
            if (token==HEAD || token==NAME) {
                if (digits & bit) {
                    if (head || (span & ~digits) || (len>1 && *s=='0')) return 0;
                    token=INTEGER;
                } else if ((span & ~ordinary) || (len==3 && !memcmp(s,"nil",3)) ||
                           (len==4 && !memcmp(s,"true",4)) || (len==5 && !memcmp(s,"false",5))) return 0;
            }
            if (token==INVALID || (t->core && token==VEC)) return 0;
            unsigned action=actions[state][token];
            if (!action) return 0;
            state=action & 255;
            ++flat;
            t->nodes[count]=(Node){offset+at,len,count+1,head?flat:len,token};
            flat+=len+head;
            if (head) {
                if (depth==S1_MAX_DEPTH) return 0;
                stack[depth++]=(struct Frame){count,state};
                state=action>>8;
                ++lists;
            }
            ++count;
        }
        offset+=last+1-((open>>last)&1);
    }
    if (state || depth) return 0;
    t->src=source;
    t->size=t->cursor=(uint32_t)size;
    t->count=count;
    t->tokens=count+2*lists;
    return 1;
}
