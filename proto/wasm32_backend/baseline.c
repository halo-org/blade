#include <wasm_simd128.h>
#include "tables.h"
typedef unsigned U;
typedef unsigned char Byte;

U fib(U n) { return n < 2 ? n : fib(n-1) + fib(n-2); }
U qsort(U *a, U lo, U hi) {
    if (hi-lo < 2) return 0;
    U end = hi-1, pivot = a[end], i = lo;
    for (U j = lo; j < end; j++) {
        U x = a[j];
        if (x < pivot) { a[j] = a[i]; a[i++] = x; }
    }
    a[end] = a[i]; a[i] = pivot;
    qsort(a,lo,i); qsort(a,i+1,hi);
    return 0;
}
U byte_scan(const Byte *p, U n, U key) {
    U sum = 0, i = 0;
    key &= 255;
    v128_t k = wasm_i8x16_splat(key);
    for (; i < (n & ~15u); i += 16) {
        v128_t eq = wasm_i8x16_eq(wasm_v128_load(p+i),k);
        sum += __builtin_popcount(wasm_i8x16_bitmask(eq));
    }
    for (; i < n; ++i) sum += p[i] == key;
    return sum;
}
U simd_dot(const U *x, const U *y, U n) {
    v128_t acc = wasm_i32x4_splat(0);
    U i = 0;
    for (; i < (n & ~3u); i += 4) {
        v128_t a = wasm_v128_load(x+i), b = wasm_v128_load(y+i);
        acc = wasm_i32x4_add(acc, wasm_i32x4_mul(a,b));
    }
    U sum = (U)wasm_i32x4_extract_lane(acc,0) + (U)wasm_i32x4_extract_lane(acc,1)
          + (U)wasm_i32x4_extract_lane(acc,2) + (U)wasm_i32x4_extract_lane(acc,3);
    for (; i < n; ++i) sum += x[i]*y[i];
    return sum;
}
static U r(U x, U n) { return __builtin_rotateright32(x,n); }
static void put(Byte *p, U x) { x = __builtin_bswap32(x); __builtin_memcpy(p,&x,4); }
U sha256(Byte *p, U n, U *out) {
    U size = (n + 72) & ~63u;
    p[n] = 128; __builtin_memset(p+n+1,0,size-n-1);
    put(p+size-8,n>>29); put(p+size-4,n<<3);
    __builtin_memcpy(out,table+64,32);
    for (U block = 0; block < size; block += 64) {
        static U w[64];
        for (U i = 0; i < 16; ++i) {
            U x;
            __builtin_memcpy(&x,p+block+4*i,4); w[i] = __builtin_bswap32(x);
        }
        for (U i = 16; i < 64; ++i) {
            U x = w[i-15], y = w[i-2];
            w[i] = w[i-16] + w[i-7] + (r(x,7)^r(x,18)^(x>>3)) + (r(y,17)^r(y,19)^(y>>10));
        }
        U a=out[0], b=out[1], c=out[2], d=out[3], e=out[4], f=out[5], g=out[6], h=out[7];
        for (U i = 0; i < 64; ++i) {
            U t1 = h + (r(e,6)^r(e,11)^r(e,25)) + (g^(e&(f^g))) + table[i] + w[i];
            U t2 = (r(a,2)^r(a,13)^r(a,22)) + ((a&b)|((a^b)&c));
            h=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
        }
        out[0]+=a; out[1]+=b; out[2]+=c; out[3]+=d;
        out[4]+=e; out[5]+=f; out[6]+=g; out[7]+=h;
    }
    for (U i = 0; i < 8; ++i) out[i] = __builtin_bswap32(out[i]);
    return 0;
}
