/* Operations used by the S1 test evaluator. Reference workloads remain unchanged. */
#include "bench.h"
#include <stdbool.h>
#include <stddef.h>
#include <inttypes.h>

typedef uint8_t u8;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int32_t i32;
typedef float f32;

#define matches(buf,off,literal) (!memcmp((buf)+(off),literal,sizeof(literal)-1))
#define ror32(x,n) (((x) >> (n)) | ((x) << (32-(n))))
#define not32(x) (~(x))

static inline u32 be32(const u8 *s, u32 i) {
    return ((u32)s[i] << 24) | (s[i+1] << 16) | (s[i+2] << 8) | s[i+3];
}

static inline u32 append_text(u8 *out, u32 pos, const char *s) {
    while (*s) out[pos++] = *s++;
    return pos;
}

static inline u32 append_u32(u8 *out, u32 pos, u32 v) {
    u8 digits[10];
    u32 n = 0;
    do {
        digits[n++] = '0' + v % 10;
        v /= 10;
    } while (v);
    while (n) out[pos++] = digits[--n];
    return pos;
}

#ifdef TEST_simd_dot
typedef f32 f32x8 __attribute__((vector_size(32)));
static inline f32x8 load8(const f32 *p, u32 i) {
    f32x8 v;
    memcpy(&v, p+i, sizeof v);
    return v;
}
#define splat8(x) ((f32x8){x,x,x,x,x,x,x,x})
static inline u32 bits32(f32 x) {
    u32 r;
    memcpy(&r, &x, sizeof r);
    return r;
}
#endif
