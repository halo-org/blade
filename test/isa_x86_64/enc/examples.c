#include "elf64.h"
#include "simd.h"

static void exit_edi(XCode *c) {
    x_pushi(c, 60);
    x_stack(c, 1, 64, xr(X_AX));
    x_simple(c, X_SYSCALL);
}
uint32_t hello(XCode *c) {
    static const char msg[] = "Hello, world!\n";
    XLabel print = {0};
    x_branch(c, X_CALL, &print, 0); /* push address of literal */
    x_bytes(c, msg, sizeof msg - 1);
    x_bind(c, &print);
    x_stack(c, 1, 64, xr(X_SI));
    x_pushi(c, 1);
    x_stack(c, 1, 64, xr(X_AX));
    x_alu(c, X_MOV, 32, X_DI, xr(X_AX), 0);
    x_pushi(c, sizeof msg - 1);
    x_stack(c, 1, 64, xr(X_DX));
    x_simple(c, X_SYSCALL);
    x_alu(c, X_XOR, 32, X_DI, xr(X_DI), 0);
    exit_edi(c);
    return x_elf_finish(c) ? c->n : 0;
}
uint32_t fib(XCode *c) {
    XLabel recurse = {0}, done = {0};
    x_imm(c, X_MOV, 32, xr(X_DI), 10);
    x_branch(c, X_CALL, &recurse, 0);
    x_alu(c, X_MOV, 32, X_DI, xr(X_AX), 0);
    exit_edi(c);
    x_bind(c, &recurse);
    x_alu(c, X_MOV, 32, X_AX, xr(X_DI), 0);
    x_imm(c, X_CMP, 32, xr(X_DI), 2);
    x_branch(c, X_B, &done, 1);
    x_stack(c, 0, 64, xr(X_DI));
    x_unary(c, X_DEC, 32, xr(X_DI));
    x_branch(c, X_CALL, &recurse, 0);
    x_stack(c, 1, 64, xr(X_DI));
    x_stack(c, 0, 64, xr(X_AX));
    x_imm(c, X_SUB, 32, xr(X_DI), 2);
    x_branch(c, X_CALL, &recurse, 0);
    x_stack(c, 1, 64, xr(X_CX));
    x_alu(c, X_ADD, 32, X_AX, xr(X_CX), 0);
    x_bind(c, &done);
    x_simple(c, X_RET);
    return x_elf_finish(c) ? c->n : 0;
}
static uint32_t dot_impl(XCode *c, int avx) {
    XLabel a = {0}, b = {0};
    if (avx) {
        x_vec(c, XV_MOVDQU, 256, 8, 0, xip(&a, 0), 0);
        x_vec(c, XV_VPMULLD, 256, 9, 8, xip(&b, 0), 0);
        x_vec(c, XV_VEXTRACTI128, 256, 9, 0, xr(10), 1);
        x_vec(c, XV_PADDD, 128, 9, 9, xr(10), 0);
    } else {
        x_vec(c, XV_MOVDQU, 0, 9, 0, xip(&a, 0), 0);
        x_vec(c, XV_MOVDQU, 0, 10, 0, xip(&b, 0), 0);
        x_vec(c, XV_PMADDWD, 0, 9, 9, xr(10), 0);
    }
    int vl = avx ? 128 : 0;
    x_vec(c, XV_PSHUFD, vl, 10, 0, xr(9), 0x4e);
    x_vec(c, XV_PADDD, vl, 9, 9, xr(10), 0);
    x_vec(c, XV_PSHUFD, vl, 10, 0, xr(9), 0xb1);
    x_vec(c, XV_PADDD, vl, 9, 9, xr(10), 0);
    x_movd(c, avx, 32, 9, xr(X_DI), 1);
    if (avx) x_simple(c, X_VZEROUPPER);
    exit_edi(c);
    x_bind(c, &a);
    for (int i = 1; i <= 8; ++i) x_put(c, i, avx ? 4 : 2);
    x_bind(c, &b);
    for (int i = 8; i >= 1; --i) x_put(c, i, avx ? 4 : 2);
    return x_elf_finish(c) ? c->n : 0;
}
uint32_t dot_sse2(XCode *c) { return dot_impl(c, 0); }
uint32_t dot_avx2(XCode *c) { return dot_impl(c, 1); }

/* Relocate the same embedded slice under two branch layouts. R13 needs
   an explicit +0 displacement and R12 needs the extended SIB index. */
static uint32_t slice_impl(XCode *c, int compact) {
    XLabel table = {0}, start = {0}, top = {0}, done = {0};
    x_branch(c, X_JMP, &start, compact);
    x_bind(c, &table);
    x_put(c, 4, 4);
    x_put(c, 1, 4);
    x_put(c, INT32_MAX - 1, 4);
    x_put(c, INT32_MAX, 4);
    x_put(c, 0x80000000, 4);
    x_bind(c, &start);
    x_lea(c, 64, X_R13, xip(&table, 4));
    x_alu(c, X_XOR, 32, X_R12, xr(X_R12), 0);
    x_imm(c, X_MOV, 32, xr(X_R8), 0x80000000);
    x_bind(c, &top);
    x_alu(c, X_MOV, 32, X_AX, xs(X_R13, X_R12, 4, 0), 0);
    x_alu(c, X_CMP, 32, X_AX, xr(X_R8), 0);
    x_branch(c, X_AE, &done, compact);
    x_unary(c, X_INC, 32, xr(X_R12));
    x_alu(c, X_CMP, 32, X_R12, xip(&table, 0), 0);
    x_branch(c, X_B, &top, compact);
    x_bind(c, &done);
    x_alu(c, X_MOV, 32, X_DI, xr(X_R12), 0);
    /* The displacement base must include the trailing imm8. */
    x_imm(c, X_CMP, 32, xip(&table, 0), 4);
    x_cmov(c, X_NE, 32, X_DI, xr(X_R8));
    exit_edi(c);
    return x_elf_finish(c) ? c->n : 0;
}
uint32_t slice_near(XCode *c) { return slice_impl(c, 0); }
uint32_t slice_short(XCode *c) { return slice_impl(c, 1); }
