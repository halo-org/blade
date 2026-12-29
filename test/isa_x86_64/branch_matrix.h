#ifndef BLADE_BRANCH_MATRIX_H
#define BLADE_BRANCH_MATRIX_H

#include "enc/x64.h"
#include <stdlib.h>

/* Compare one indexed slot with an immediate, then skip one register
   write. Feed the exact same encodings to the model, CPU and objdump. */
enum { BRANCH_CASES = 8 * 4 * 4 * 8 * 8 * 16 * 2, FALLTHROUGH = 0x13572468 };
typedef struct {
    uint8_t code[32];
    unsigned reg, index, scale, width, cc, jump, move, size;
    int disp;
    int64_t imm;
} IndexedBranch;

static void encode_branch(IndexedBranch *b, unsigned n)
{
    static const unsigned regs[][2] = {
        {X_BP,X_CX}, {X_R13,X_CX}, {X_BP,X_R12}, {X_R13,X_R12},
        {X_R12,X_DI}, {X_R12,X_R10}, {X_BX,X_R12}, {X_R8,X_R9}
    };
    static const int disp[] = {-255,-129,-128,-1,0,1,127,128};
    static const int bytes[] = {-128,-127,-1,0,1,15,126,127};
    unsigned rel8 = n % 2;
    n /= 2;
    b->cc = n % 16;
    n /= 16;
    unsigned value = n % 8;
    n /= 8;
    b->disp = disp[n % 8];
    n /= 8;
    b->width = 8u << (n % 4);
    n /= 4;
    b->scale = 1u << (n % 4);
    n /= 4;
    b->reg = regs[n][0];
    b->index = regs[n][1];
    int64_t limit = INT64_C(1) << (b->width == 16 ? 15 : 31);
    const int64_t wide[] = {-limit,-129,-128,-1,0,127,128,limit-1};
    b->imm = b->width == 8 ? bytes[value] : wide[value];
    XLabel end = {0};
    XFix fix;
    XCode c = x_init(b->code, sizeof b->code, &fix, 1);
    x_imm(&c, X_CMP, b->width, xs(b->reg, b->index, b->scale, b->disp), b->imm);
    b->jump = c.n;
    x_branch(&c, b->cc, &end, rel8);
    b->move = c.n;
    x_imm(&c, X_MOV, 32, xr(X_R15), FALLTHROUGH);
    x_bind(&c, &end);
    if (!x_link(&c) || b->move - b->jump != (rel8 ? 2u : 6u)) abort();
    b->size = c.n;
}
#endif
