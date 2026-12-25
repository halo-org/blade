#include "kernels.h"

const char *const names[KERNELS] = {"divmod", "clamp", "bits", "lower_bound", "crc32c", "sum"};

/* Same SysV ABI and ISA as the generated kernels. The functions escape
 * through the reference table in a separate translation unit. */
static Word divmod(Word x, Word y, Word z) {
    (void)y; (void)z;
    return x/10 ^ x%10;
}
static Word clamp(Word x, Word lo, Word hi) {
    Word v = x < lo ? lo : x;
    return v > hi ? hi : v;
}
static Word bits(Word x, Word y, Word z) {
    (void)y; (void)z;
    return x ? __builtin_popcountll(x) + __builtin_clzll(x) + __builtin_ctzll(x) : 128;
}
static Word lower_bound(Word base, Word n, Word key) {
    const Word *a = (const Word *)base;
    Word lo = 0;
    while (lo < n) {
        Word mid = (lo+n) >> 1;
        if (a[mid] < key) lo = mid+1;
        else n = mid;
    }
    return lo;
}
static Word crc32c(Word base, Word n, Word seed) {
    const Word *a = (const Word *)base;
    Word crc = (uint32_t)seed;
    for (Word i = 0; i < n; i++) crc = __builtin_ia32_crc32di(crc, a[i]);
    return crc;
}
static Word sum(Word base, Word n, Word seed) {
    const Word *a = (const Word *)base;
    for (Word i = 0; i < n; i++) seed += a[i];
    return seed;
}
const Fn reference[KERNELS] = {divmod, clamp, bits, lower_bound, crc32c, sum};

#define IN(r) {.op=ARG, .reg=r}
#define V(opcode, rd, ...) {.op=opcode, .reg=rd, __VA_ARGS__}
#define RET(id) {.op=RETURN, .a=id}
#define ONE(nr) .n=nr, .nb=1, .block={{1,nr,0}}
#define JOIN(r,x,y) V(PHI,r,.a=x,.b=y)
#define LOOP(opcode, init, copy) { \
    .n=18, .nb=3, .block={{1,6,0},{7,16,1},{17,18,0}}, .row={ \
        [1]=IN(X_DI), [2]=IN(X_SI), [3]=IN(X_DX), \
        [4]=V(init,X_AX,.a=3), [5]=V(LIT,X_CX,.k=0), \
        [6]={.op=NZ,.a=2,.yes=1,.no=2,.likely=1}, \
        [7]=JOIN(X_SI,2,15), [8]=JOIN(X_CX,5,14), [9]=JOIN(X_AX,4,13), \
        [10]=V(ADDR,X_R8,.a=1,.b=8,.scale=8), [11]=V(LOAD,X_R9,.a=10), \
        [12]=V(opcode,X_AX,.a=9,.b=11), [13]=V(copy,X_AX,.a=12), \
        [14]=V(ADDI,X_CX,.a=8,.k=1), [15]=V(ADDI,X_SI,.a=7,.k=-1), \
        [16]={.op=NZ,.a=15,.yes=1,.no=2,.likely=1}, \
        [17]=JOIN(X_AX,4,13), [18]=RET(17) } }

const Mir kernels[KERNELS] = {
    [DIVMOD]={ONE(5), .row={
        [1]=IN(X_DI), [2]=V(UDIV,X_CX,.a=1,.k=10), [3]=V(UMOD,X_DI,.a=1,.k=10),
        [4]=V(XOR,X_CX,.a=2,.b=3), [5]=RET(4)}},
    [CLAMP]={ONE(6), .row={
        [1]=IN(X_DI), [2]=IN(X_SI), [3]=IN(X_DX),
        [4]=V(SEL,X_AX,.a=1,.b=2,.c=2,.d=1,.cc=X_B),
        [5]=V(SEL,X_AX,.a=4,.b=3,.c=3,.d=4,.cc=X_A), [6]=RET(5)}},
    [BITS]={ONE(8), .row={
        [1]=IN(X_DI), [2]=V(POP,X_AX,.a=1), [3]=V(CLZ,X_SI,.a=1),
        [4]=V(CTZ,X_CX,.a=1), [5]=V(Z32,X_AX,.a=2),
        [6]=V(ADD,X_AX,.a=5,.b=3), [7]=V(ADD,X_AX,.a=6,.b=4), [8]=RET(7)}},
    /* Store the cold exit block after the body. Branch inversion makes
     * entry fall through and the loop needs only its back-edge branch. */
    [SEARCH]={.n=17, .nb=3, .block={{1,5,0},{6,15,1},{16,17,0}}, .row={
        [1]=IN(X_DI), [2]=IN(X_SI), [3]=IN(X_DX), [4]=V(LIT,X_AX,.k=0),
        [5]={.op=NZ,.a=2,.yes=1,.no=2,.likely=1},
        [6]=JOIN(X_AX,4,14), [7]=JOIN(X_SI,2,13),
        [8]=V(ADD,X_CX,.a=6,.b=7), [9]=V(SHRI,X_CX,.a=8,.k=1),
        [10]=V(ADDR,X_R8,.a=1,.b=9,.scale=8), [11]=V(LOAD,X_R8,.a=10),
        [12]=V(ADDI,X_R9,.a=9,.k=1),
        [13]=V(SEL,X_SI,.a=11,.b=3,.c=9,.d=7,.cc=X_AE),
        [14]=V(SEL,X_AX,.a=11,.b=3,.c=12,.d=6,.cc=X_B),
        [15]={.op=BR,.a=14,.b=13,.cc=X_B,.yes=1,.no=2,.likely=1},
        [16]=JOIN(X_AX,4,14), [17]=RET(16)}},
    [CRC32C]=LOOP(CRC,Z32,Z32),
    [SUM]=LOOP(ADD,COPY,COPY)
};
