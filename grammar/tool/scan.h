/* A bit per input byte. SIMD scans only complete 64-byte intervals;
 * the scalar scanner handles the tail, strings and unfused list heads. */
typedef struct { uint64_t delim, open, close, unusual; } Masks;
typedef Masks (*Scanner)(const char *);

#if !defined(S1_SCALAR) && (defined(__x86_64__) || defined(__i386__)) && \
    (defined(__GNUC__) || defined(__clang__))
#include <immintrin.h>
#define S1_X86 1
__attribute__((target("sse2"))) static inline __m128i range(__m128i v, int lo, int hi) {
    __m128i shifted = _mm_add_epi8(v,_mm_set1_epi8((char)(128-lo)));
    return _mm_cmpgt_epi8(_mm_set1_epi8((char)(hi-lo-127)),shifted);
}

__attribute__((target("sse2"))) static Masks sse2(const char *p) {
    Masks m = {0};
    for (unsigned i = 0; i < 64; i += 16) {
        __m128i x = _mm_loadu_si128((const __m128i *)(p+i));
#define EQ(c) _mm_cmpeq_epi8(x,_mm_set1_epi8(c))
#define BITS(v) ((uint64_t)_mm_movemask_epi8(v) << i)
        __m128i gap = _mm_or_si128(_mm_or_si128(EQ(9),EQ(10)),_mm_or_si128(EQ(13),EQ(32)));
        __m128i alpha = range(_mm_or_si128(x,_mm_set1_epi8(32)),'a','z');
        __m128i words = _mm_or_si128(alpha,_mm_or_si128(range(x,'0','9'),EQ('_')));
        m.delim |= BITS(gap);
        m.open |= BITS(EQ('('));
        m.close |= BITS(EQ(')'));
        m.unusual |= BITS(words);
#undef EQ
#undef BITS
    }
    m.delim |= m.open | m.close;
    m.unusual = ~(m.unusual | m.delim);
    return m;
}

#ifndef S1_SSE2
/* Match low and high ASCII nibbles independently. A bit survives iff
 * both nibbles belong to the same class. High bytes shuffle to zero. */
__attribute__((target("avx2"))) static Masks avx2(const char *p) {
    /* Control spaces, space, left/right parens, A-O/a-o, P-Z/p-z,
     * decimal digits and underscore respectively. */
    enum { C=1, S=2, L=4, R=8, A=16, P=32, D=64, U=128 };
    const __m256i lo = _mm256_broadcastsi128_si256(_mm_setr_epi8(
        S+P+D,A+P+D,A+P+D,A+P+D,A+P+D,A+P+D,A+P+D,A+P+D,
        L+A+P+D,R+C+A+P+D,C+A+P,A,A,C+A,A,(char)(A+U)));
    const __m256i hi = _mm256_broadcastsi128_si256(_mm_setr_epi8(
        C,0,S+L+R,D,A,(char)(P+U),A,P,0,0,0,0,0,0,0,0));
    Masks m = {0};
    for (unsigned i = 0; i < 64; i += 32) {
        __m256i x = _mm256_loadu_si256((const __m256i *)(p+i));
        __m256i upper = _mm256_and_si256(_mm256_srli_epi16(x,4),_mm256_set1_epi8(15));
        __m256i tag = _mm256_and_si256(_mm256_shuffle_epi8(lo,x),_mm256_shuffle_epi8(hi,upper));
#define MATCH(v,c) ((uint64_t)(uint32_t)_mm256_movemask_epi8(_mm256_cmpeq_epi8(v,_mm256_set1_epi8(c))) << i)
        m.delim |= MATCH(_mm256_and_si256(tag,_mm256_set1_epi8(15)),0);
        m.open |= MATCH(tag,L);
        m.close |= MATCH(tag,R);
        m.unusual |= MATCH(tag,0);
#undef MATCH
    }
    m.delim = ~m.delim;
    return m;
}
#endif
#endif
