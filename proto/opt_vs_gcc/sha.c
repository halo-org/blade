#include "compiler.h"

/* SHA-NI instruction selection for a sequential compression chain. Logical
   ABCDEFGH is kept as FEBA / HGDC, least significant dword first. */
void sha256(Code *g, const Plan *p) {
    static const uint32_t k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5,
        0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
        0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
        0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7,
        0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
        0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
        0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5,
        0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
        0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
    };
    static const uint32_t iv[] = {
        0x9b05688c,0x510e527f,0xbb67ae85,0x6a09e667,
        0x5be0cd19,0x1f83d9ab,0xa54ff53a,0x3c6ef372
    };
    static const uint8_t be[] = {3,2,1,0,7,6,5,4,11,10,9,8,15,14,13,12};
    XCode *c = &g->x;
    XLabel *start = label(g), *table = label(g), *loop = label(g);
    jump(c,X_JMP,start);
    align_code(c,16);
    bind(c,table);
    x_bytes(c,k,sizeof k);
    x_bytes(c,iv,sizeof iv);
    x_bytes(c,be,sizeof be);
    bind(c,start);
    /* For a whole-block source, exactly one extra block holds padding. */
    unsigned n = p->ir.n;
    x_vec(c,XV_PXOR,0,0,0,xr(0),0);
    for (int i = 0; i < 64; i += 16) x_vec(c,XV_MOVDQA_ST,0,0,0,xm(R15,n+i),0);
    x_imm(c,X_MOV,8,xm(R15,n),128);
    lit(c,AX,__builtin_bswap64((uint64_t)n*8));
    store(c,xm(R15,n+56),AX);
    x_vec(c,XV_MOVDQA,0,1,0,xip(table,256),0);
    x_vec(c,XV_MOVDQA,0,2,0,xip(table,272),0);
    x_vec(c,XV_MOVDQA,0,10,0,xip(table,288),0);
    mov(c,AX,R15);
    x_lea(c,64,CX,xm(R15,n+64));
    align_code(c,16);
    bind(c,loop);
    x_vec(c,XV_MOVDQA,0,8,0,xr(1),0);
    x_vec(c,XV_MOVDQA,0,9,0,xr(2),0);
    for (int q = 0; q < 16; ++q) {
        int w = 3+(q&3), next = 3+((q+1)&3), third = 3+((q+2)&3), last = 3+((q+3)&3);
        if (q < 4) {
            x_vec(c,XV_MOVDQA,0,w,0,xm(AX,16*q),0);
            x_form(c,0x600,128,w,128,xr(10),-1,0,0); /* pshufb */
        } else {
            x_form(c,0x2cc,128,w,128,xr(next),-1,0,0); /* sha256msg1 */
            x_vec(c,XV_MOVDQA,0,7,0,xr(last),0);
            x_form(c,0x70f,128,7,128,xr(third),-1,4,1); /* align W[t-7] */
            x_vec(c,XV_PADDD,0,w,w,xr(7),0);
            x_form(c,0x2cd,128,w,128,xr(last),-1,0,0); /* sha256msg2 */
        }
        x_vec(c,XV_MOVDQA,0,0,0,xr(w),0);
        x_vec(c,XV_PADDD,0,0,0,xip(table,16*q),0);
        x_form(c,0x2cb,128,2,128,xr(1),-1,0,0); /* sha256rnds2 */
        x_vec(c,XV_PSHUFD,0,0,0,xr(0),14);
        x_form(c,0x2cb,128,1,128,xr(2),-1,0,0);
    }
    x_vec(c,XV_PADDD,0,1,1,xr(8),0);
    x_vec(c,XV_PADDD,0,2,2,xr(9),0);
    imm(c,X_ADD,AX,p->step);
    op(c,X_CMP,AX,CX);
    jump(c,X_B,loop);
    x_vec(c,XV_PSHUFD,0,0,0,xr(1),14);
    x_form(c,0x57e,64,0,64,xr(R12),-1,0,0);
    x_vec(c,XV_MOVDQU_ST,0,1,0,xm(SP,40),0);
    x_vec(c,XV_MOVDQU_ST,0,2,0,xm(SP,56),0);
}
