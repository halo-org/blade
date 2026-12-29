#ifndef BLADE_BRANCH_MATRIX_H
#define BLADE_BRANCH_MATRIX_H

#include "enc/x64.h"
#include <stdlib.h>

/* Use the same indexed operands for each flag consumer. The CPU, model
   and objdump each see exactly the same instruction encodings. */
enum { INDEXED_OPERANDS = 8 * 4 * 4 * 8 * 8 * 16, BRANCH_CASES = 2 * INDEXED_OPERANDS,
       CARRY_CASES = 2 * INDEXED_OPERANDS, PARTIAL_CASES = 2 * INDEXED_OPERANDS,
       SELECT_CASES = 3 * INDEXED_OPERANDS,
       FLAG_SLOT = 1024, FALLTHROUGH = 0x13572468 };
typedef struct {
    uint8_t code[32];
    unsigned reg, index, scale, width, cc, edge, next, move, size;
    int disp;
    int64_t imm;
} IndexedCase;

static void indexed_operands(IndexedCase *b, unsigned n)
{
    static const unsigned regs[][2] = {
        {X_BP,X_CX}, {X_R13,X_CX}, {X_BP,X_R12}, {X_R13,X_R12},
        {X_R12,X_DI}, {X_R12,X_R10}, {X_BX,X_R12}, {X_R8,X_R9}
    };
    static const int disp[] = {-255,-129,-128,-1,0,1,127,128};
    static const int bytes[] = {-128,-127,-1,0,1,15,126,127};
    b->cc = n % 16;
    n /= 16;
    unsigned value = n % 8;
    n /= 8;
    b->edge = n % 8;
    b->disp = disp[b->edge];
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
}

static void encode_branch(IndexedCase *b, unsigned n)
{
    indexed_operands(b, n / 2);
    unsigned rel8 = n % 2;
    XLabel end = {0};
    XFix fix;
    XCode c = x_init(b->code, sizeof b->code, &fix, 1);
    x_imm(&c, X_CMP, b->width, xs(b->reg, b->index, b->scale, b->disp), b->imm);
    b->next = c.n;
    x_branch(&c, b->cc, &end, rel8);
    b->move = c.n;
    x_imm(&c, X_MOV, 32, xr(X_R15), FALLTHROUGH);
    x_bind(&c, &end);
    if (!x_link(&c) || b->move - b->next != (rel8 ? 2u : 6u)) abort();
    b->size = c.n;
}

static void encode_carry(IndexedCase *b, unsigned n)
{
    indexed_operands(b, n / 2);
    XCode c = x_init(b->code, sizeof b->code, NULL, 0);
    XRM slot = xs(b->reg, b->index, b->scale, b->disp);
    x_imm(&c, n & 1 ? X_SBB : X_ADC, b->width, slot, b->imm);
    b->next = c.n;
    x_set(&c, b->cc, xs(b->reg, b->index, b->scale, b->disp + FLAG_SLOT));
    if (!x_link(&c)) abort();
    b->size = c.n;
}

/* INC and DEC replace the arithmetic flags except for CF, which flows
   from CMP to SETcc. Both arithmetic instructions address the same word. */
static void encode_partial(IndexedCase *b, unsigned n)
{
    indexed_operands(b, n / 2);
    XCode c = x_init(b->code, sizeof b->code, NULL, 0);
    XRM slot = xs(b->reg, b->index, b->scale, b->disp);
    x_imm(&c, X_CMP, b->width, slot, b->imm);
    b->next = c.n;
    x_unary(&c, n & 1 ? X_DEC : X_INC, b->width, slot);
    b->move = c.n;
    x_set(&c, b->cc, xs(b->reg, b->index, b->scale, b->disp + FLAG_SLOT));
    if (!x_link(&c)) abort();
    b->size = c.n;
}

/* Two update operations and two destinations for each non-byte width.
   Each group of 1024 operands shares a width, scale and register pair. */
static void encode_select(IndexedCase *b, unsigned n)
{
    unsigned row = n / 4, group = 16 * 8 * 8;
    indexed_operands(b, row + group * (1 + row / (3 * group)));
    XCode c = x_init(b->code, sizeof b->code, NULL, 0);
    XRM slot = xs(b->reg, b->index, b->scale, b->disp);
    x_imm(&c, n & 1 ? X_SUB : X_ADD, b->width, slot, b->imm);
    b->next = c.n;
    x_cmov(&c, b->cc, b->width, n & 2 ? X_R15 : X_DX, slot);
    b->move = c.n;
    x_set(&c, b->cc, xs(b->reg, b->index, b->scale, b->disp + FLAG_SLOT));
    if (!x_link(&c)) abort();
    b->size = c.n;
}
#endif
