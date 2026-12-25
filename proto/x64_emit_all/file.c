#include "examples.h"

/* Read in 64 KiB batches. R12=fd, R13=buffer, R14=total bytes,
   R15=uncompressed bytes. A short read may leave 0..63 bytes to carry. */
void file_main(XCode *c) {
    XLabel retry = {0}, read = {0}, count = {0}, blocks = {0}, tail = {0};
    XLabel pad = {0}, last = {0}, final = {0}, fail = {0}, done = {0};
    push(c,X_BX);
    for (int i = X_R12; i <= X_R15; ++i) push(c,i);
    x_imm(c,X_CMP,32,xr(X_DI),2);
    x_branch(c,X_NE,&fail,0);
    x_alu(c,X_MOV,64,X_SI,xm(X_SI,8),0);
    x_imm(c,X_MOV,64,xr(X_DI),-100);
    imm(c,X_DX,0);
    imm(c,X_CX,0);
    x_bind(c,&retry);
    x_call(c,"rt_openat");
    x_imm(c,X_CMP,64,xr(X_AX),-4);
    x_branch(c,X_E,&retry,1);
    rr(c,X_TEST,X_AX,X_AX);
    x_branch(c,X_S,&fail,0);
    rr(c,X_MOV,X_R12,X_AX);
    x_lea(c,64,X_R13,xsym("buffer",0));
    imm(c,X_R14,0);
    imm(c,X_R15,0);
    x_bind(c,&read);
    rr(c,X_MOV,X_DI,X_R12);
    x_lea(c,64,X_SI,xs(X_R13,X_R15,1,0));
    imm(c,X_DX,65536);
    x_call(c,"rt_fill");
    rr(c,X_TEST,X_AX,X_AX);
    x_branch(c,X_S,&fail,0);
    x_branch(c,X_E,&pad,0);
    x_alu(c,X_ADD,64,X_R14,xr(X_AX),0);
    x_alu(c,X_ADD,64,X_R15,xr(X_AX),0);
    x_lea(c,64,X_R8,xsym("histogram",0));
    x_bind(c,&count);
    x_extend(c,0,32,X_DX,8,xm(X_SI,0));
    x_unary(c,X_INC,64,xs(X_R8,X_DX,8,0));
    x_unary(c,X_INC,64,xr(X_SI));
    x_unary(c,X_DEC,32,xr(X_AX));
    x_branch(c,X_NE,&count,1);
    mov64(c,X_BX,X_R13);
    x_bind(c,&blocks);
    x_imm(c,X_CMP,64,xr(X_R15),64);
    x_branch(c,X_B,&tail,1);
    mov64(c,X_DI,X_BX);
    x_call(c,"sha_block");
    x_imm(c,X_ADD,64,xr(X_BX),64);
    x_imm(c,X_SUB,64,xr(X_R15),64);
    x_branch(c,X_JMP,&blocks,1);
    x_bind(c,&tail);
    mov64(c,X_DI,X_R13);
    mov64(c,X_SI,X_BX);
    mov64(c,X_CX,X_R15);
    x_simple(c,X_REP_MOVSB);
    x_branch(c,X_JMP,&read,0);

    x_bind(c,&pad);
    rr(c,X_MOV,X_DI,X_R12);
    x_call(c,"rt_close");
    rr(c,X_TEST,X_AX,X_AX);
    x_branch(c,X_NE,&fail,0);
    x_lea(c,64,X_DI,xs(X_R13,X_R15,1,0));
    x_imm(c,X_MOV,8,xm(X_DI,0),128);
    x_unary(c,X_INC,64,xr(X_DI));
    imm(c,X_CX,127);
    x_simple(c,X_REP_STOSB); /* AL is zero after close */
    x_shift(c,X_SHL,64,xr(X_R14),3);
    x_bswap(c,64,X_R14);
    mov64(c,X_DI,X_R13);
    x_imm(c,X_CMP,64,xr(X_R15),56);
    x_branch(c,X_B,&last,1);
    x_call(c,"sha_block");
    x_lea(c,64,X_DI,xm(X_R13,64));
    x_bind(c,&last);
    x_alu(c,X_MOV,64,X_R14,xm(X_DI,56),1);
    x_call(c,"sha_block");
    x_lea(c,64,X_BX,xsym("digest",0));
    imm(c,X_CX,8);
    x_bind(c,&final);
    x_alu(c,X_MOV,32,X_AX,xs(X_BX,X_CX,4,-4),0);
    x_bswap(c,32,X_AX);
    x_alu(c,X_MOV,32,X_AX,xs(X_BX,X_CX,4,-4),1);
    x_unary(c,X_DEC,32,xr(X_CX));
    x_branch(c,X_NE,&final,1);
    /* Binary stdout: digest, then 256 little-endian 64-bit counters. */
    for (int i = 0; i < 2; ++i) {
        imm(c,X_DI,1);
        x_lea(c,64,X_SI,xsym(i ? "histogram" : "digest",0));
        imm(c,X_DX,i ? 2048 : 32);
        x_call(c,"rt_flush");
        rr(c,X_TEST,X_AX,X_AX);
        x_branch(c,X_NE,&fail,1);
    }
    x_branch(c,X_JMP,&done,1);
    x_bind(c,&fail);
    imm(c,X_AX,1);
    x_bind(c,&done);
    for (int i = X_R15; i >= X_R12; --i) pop(c,i);
    pop(c,X_BX);
    x_simple(c,X_RET);
    x_function(c,"blade_main");
    x_define(c,"buffer",X_BSS,true,64,65536+128);
    x_define(c,"histogram",X_BSS,true,8,2048);
}

/* SHA-256 compression. Rotation triples use ECX as scratch. */
static void sigma(XCode *c, int dst, int src, int p, int q, int r, int last) {
    rr(c,X_MOV,dst,src);
    x_shift(c,X_ROR,32,xr(dst),p);
    rr(c,X_MOV,X_CX,src);
    x_shift(c,X_ROR,32,xr(X_CX),q);
    rr(c,X_XOR,dst,X_CX);
    rr(c,X_MOV,X_CX,src);
    x_shift(c,last,32,xr(X_CX),r);
    rr(c,X_XOR,dst,X_CX);
}

void sha_module(XCode *c) {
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
    static const uint32_t initial[8] = {
        0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
        0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19
    };
    XLabel expand = {0}, round = {0};
    push(c,X_BX);
    for (int i = X_R12; i <= X_R15; ++i) push(c,i);
    x_imm(c,X_SUB,64,xr(X_SP),256);
    for (int i = 0; i < 16; ++i) {
        x_alu(c,X_MOV,32,X_AX,xm(X_DI,4*i),0);
        x_bswap(c,32,X_AX);
        x_alu(c,X_MOV,32,X_AX,xm(X_SP,4*i),1);
    }
    imm(c,X_DI,16);
    x_bind(c,&expand);
    x_alu(c,X_MOV,32,X_DX,xs(X_SP,X_DI,4,-60),0);
    sigma(c,X_AX,X_DX,7,18,3,X_SHR);
    x_alu(c,X_MOV,32,X_DX,xs(X_SP,X_DI,4,-8),0);
    sigma(c,X_SI,X_DX,17,19,10,X_SHR);
    rr(c,X_ADD,X_AX,X_SI);
    x_alu(c,X_ADD,32,X_AX,xs(X_SP,X_DI,4,-28),0);
    x_alu(c,X_ADD,32,X_AX,xs(X_SP,X_DI,4,-64),0);
    x_alu(c,X_MOV,32,X_AX,xs(X_SP,X_DI,4,0),1);
    x_unary(c,X_INC,32,xr(X_DI));
    x_imm(c,X_CMP,32,xr(X_DI),64);
    x_branch(c,X_B,&expand,1);

    /* R8..R15 hold a..h. EAX = T1, ESI = T1+T2. */
    for (int i = 0; i < 8; ++i) x_alu(c,X_MOV,32,X_R8+i,xsym("digest",4*i),0);
    x_lea(c,64,X_BX,xsym("round_k",0));
    imm(c,X_DI,0);
    x_bind(c,&round);
    sigma(c,X_AX,X_R12,6,11,25,X_ROR);
    rr(c,X_MOV,X_DX,X_R13);
    rr(c,X_XOR,X_DX,X_R14);
    rr(c,X_AND,X_DX,X_R12);
    rr(c,X_XOR,X_DX,X_R14);
    rr(c,X_ADD,X_AX,X_DX);
    rr(c,X_ADD,X_AX,X_R15);
    x_alu(c,X_ADD,32,X_AX,xs(X_BX,X_DI,4,0),0);
    x_alu(c,X_ADD,32,X_AX,xs(X_SP,X_DI,4,0),0);
    sigma(c,X_SI,X_R8,2,13,22,X_ROR);
    rr(c,X_MOV,X_DX,X_R8);
    rr(c,X_XOR,X_DX,X_R9);
    rr(c,X_AND,X_DX,X_R10);
    rr(c,X_MOV,X_CX,X_R8);
    rr(c,X_AND,X_CX,X_R9);
    rr(c,X_XOR,X_DX,X_CX);
    rr(c,X_ADD,X_SI,X_DX);
    rr(c,X_ADD,X_SI,X_AX);
    for (int i = X_R15; i > X_R8; --i) rr(c,X_MOV,i,i-1);
    rr(c,X_ADD,X_R12,X_AX);
    rr(c,X_MOV,X_R8,X_SI);
    x_unary(c,X_INC,32,xr(X_DI));
    x_imm(c,X_CMP,32,xr(X_DI),64);
    x_branch(c,X_B,&round,0);
    for (int i = 0; i < 8; ++i) x_alu(c,X_ADD,32,X_R8+i,xsym("digest",4*i),1);
    x_imm(c,X_ADD,64,xr(X_SP),256);
    for (int i = X_R15; i >= X_R12; --i) pop(c,i);
    pop(c,X_BX);
    x_simple(c,X_RET);
    x_function(c,"sha_block");
    x_bytes(c,k,sizeof k);
    x_define(c,"round_k",X_RODATA,true,4,0);
    x_bytes(c,initial,sizeof initial);
    x_define(c,"digest",X_DATA,false,4,0);
}
