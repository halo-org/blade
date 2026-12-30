#ifndef BLADE_BRANCH_MATRIX_H
#define BLADE_BRANCH_MATRIX_H

#include "enc/x64.h"
#include <stdlib.h>

/* Use the same indexed operands for each flag consumer. The CPU, model
   and objdump each see exactly the same instruction encodings. */
enum { INDEXED_OPERANDS = 8 * 4 * 4 * 8 * 8 * 16, BRANCH_CASES = 2 * INDEXED_OPERANDS,
       CARRY_CASES = 2 * INDEXED_OPERANDS, PARTIAL_CASES = 2 * INDEXED_OPERANDS,
       SELECT_CASES = 3 * INDEXED_OPERANDS, UNARY_CASES = 4 * INDEXED_OPERANDS,
       ALIAS_CASES = 4 * INDEXED_OPERANDS, BYTE_CARRY_CASES = 4 * INDEXED_OPERANDS,
       LIMB_CASES = 4 * INDEXED_OPERANDS, TOP_BYTE_CASES = 4 * INDEXED_OPERANDS,
       ROTATE_CASES = 4 * INDEXED_OPERANDS, SHIFT_CARRY_CASES = 4 * INDEXED_OPERANDS,
       FEEDBACK_CASES = 4 * INDEXED_OPERANDS,
       SHIFT_BIT_CASES = 8 * 4 * 3 * 8 * 9 * 8 * 3 * 2,
       FLAG_SLOT = 1024, FALLTHROUGH = 0x13572468 };
typedef struct {
    uint8_t code[40];
    unsigned count, bit, shift, compare, high, byte_carry, set_low;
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
    b->byte_carry = 0;
    b->set_low = 0;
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

/* NOT passes the incoming carry through to the next update. NEG
   replaces it with the nonzero predicate on the same memory word. */
static void encode_unary(IndexedCase *b, unsigned n)
{
    indexed_operands(b, n / 4);
    XCode c = x_init(b->code, sizeof b->code, NULL, 0);
    XRM slot = xs(b->reg, b->index, b->scale, b->disp);
    x_unary(&c, n & 2 ? X_NEG : X_NOT, b->width, slot);
    b->next = c.n;
    x_imm(&c, n & 1 ? X_SBB : X_ADC, b->width, slot, b->imm);
    b->move = c.n;
    x_set(&c, b->cc, xs(b->reg, b->index, b->scale, b->disp + FLAG_SLOT));
    if (!x_link(&c)) abort();
    b->size = c.n;
}

/* Carry the bit shifted out of an indexed word into an immediate
   update of the same word, then store the selected arithmetic flag. */
static void encode_shift_carry(IndexedCase *b, unsigned n)
{
    indexed_operands(b, n / 4);
    XCode c = x_init(b->code, sizeof b->code, NULL, 0);
    XRM slot = xs(b->reg, b->index, b->scale, b->disp);
    x_shift(&c, n & 2 ? X_SHR : X_SHL, b->width, slot, 1);
    b->next = c.n;
    x_imm(&c, n & 1 ? X_SBB : X_ADC, b->width, slot, b->imm);
    b->move = c.n;
    x_set(&c, b->cc, xs(b->reg, b->index, b->scale, b->disp + FLAG_SLOT));
    if (!x_link(&c)) abort();
    b->size = c.n;
}

/* Write the condition into the low byte of its own input. The final
   full-width operation must use both that byte and the original CF. */
static void encode_feedback(IndexedCase *b, unsigned n)
{
    indexed_operands(b, n / 4);
    b->set_low = 1;
    XCode c = x_init(b->code, sizeof b->code, NULL, 0);
    XRM slot = xs(b->reg, b->index, b->scale, b->disp);
    x_imm(&c, n & 1 ? X_SUB : X_ADD, b->width, slot, b->imm);
    b->next = c.n;
    x_set(&c, b->cc, slot);
    b->move = c.n;
    x_imm(&c, n & 2 ? X_SBB : X_ADC, b->width, slot, ~b->imm);
    if (!x_link(&c)) abort();
    b->size = c.n;
}

/* A REX prefix on CMP must not carry over to the byte destination.
   Both the overwritten and the preserved byte contribute to the extension. */
static void encode_alias(IndexedCase *b, unsigned n)
{
    indexed_operands(b, n / 4);
    b->high = (n >> 1) & 1;
    XCode c = x_init(b->code, sizeof b->code, NULL, 0);
    x_imm(&c, X_CMP, b->width, xs(b->reg, b->index, b->scale, b->disp), b->imm);
    b->next = c.n;
    x_set(&c, b->cc, xr(b->high ? X_AH : X_AX));
    b->move = c.n;
    x_extend(&c, n & 1, 32, X_AX, 16, xr(X_AX));
    if (!x_link(&c)) abort();
    b->size = c.n;
}

/* Consume the borrow between two indexed memory operations. The
   middle instruction must address AH and AL without a REX prefix. */
static void encode_byte_carry(IndexedCase *b, unsigned n)
{
    indexed_operands(b, n / 4);
    b->byte_carry = 1;
    b->high = (n >> 1) & 1;
    XCode c = x_init(b->code, sizeof b->code, NULL, 0);
    x_imm(&c, X_CMP, b->width, xs(b->reg, b->index, b->scale, b->disp), b->imm);
    b->next = c.n;
    x_alu(&c, n & 1 ? X_SBB : X_ADC, 8, b->high ? X_AX : X_AH,
          xr(b->high ? X_AH : X_AX), 1);
    b->move = c.n;
    x_set(&c, b->cc, xs(b->reg, b->index, b->scale, b->disp + FLAG_SLOT));
    if (!x_link(&c)) abort();
    b->size = c.n;
}

/* Pass CF from one indexed word to its immediate neighbor. Crossing
   the word boundary can also change the displacement encoding. */
static void encode_limbs(IndexedCase *b, unsigned n)
{
    indexed_operands(b, n / 4);
    XCode c = x_init(b->code, sizeof b->code, NULL, 0);
    x_imm(&c, n & 1 ? X_SBB : X_ADC, b->width,
          xs(b->reg, b->index, b->scale, b->disp), b->imm);
    b->next = c.n;
    x_imm(&c, n & 2 ? X_SBB : X_ADC, b->width,
          xs(b->reg, b->index, b->scale, b->disp + (int)b->width / 8), ~b->imm);
    b->move = c.n;
    x_set(&c, b->cc, xs(b->reg, b->index, b->scale, b->disp + FLAG_SLOT));
    if (!x_link(&c)) abort();
    b->size = c.n;
}

/* Update the high byte of the same word through a second SIB operand.
   INC and DEC preserve the carry from the full-width update. */
static void encode_top_byte(IndexedCase *b, unsigned n)
{
    indexed_operands(b, n / 4);
    XCode c = x_init(b->code, sizeof b->code, NULL, 0);
    x_imm(&c, n & 1 ? X_SUB : X_ADD, b->width,
          xs(b->reg, b->index, b->scale, b->disp), b->imm);
    b->next = c.n;
    x_unary(&c, n & 2 ? X_DEC : X_INC, 8,
            xs(b->reg, b->index, b->scale, b->disp + (int)b->width / 8 - 1));
    b->move = c.n;
    x_set(&c, b->cc, xs(b->reg, b->index, b->scale, b->disp + FLAG_SLOT));
    if (!x_link(&c)) abort();
    b->size = c.n;
}

/* A one-bit rotate defines CF and OF but preserves the other status
   flags from the preceding indexed arithmetic operation. */
static void encode_rotate(IndexedCase *b, unsigned n)
{
    indexed_operands(b, n / 4);
    XCode c = x_init(b->code, sizeof b->code, NULL, 0);
    XRM slot = xs(b->reg, b->index, b->scale, b->disp);
    x_imm(&c, n & 1 ? X_SBB : X_ADC, b->width, slot, b->imm);
    b->next = c.n;
    x_shift(&c, n & 2 ? X_ROR : X_ROL, b->width, slot, 1);
    b->move = c.n;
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

/* Shift a SIB word and set one bit. The carry selects the updated
   word through a different address form. The fixture ends exactly
   two pages above the data base, including the final flag-defining CMP. */
static void encode_shift_bit(IndexedCase *b, unsigned n)
{
    static const unsigned counts[] = {0,1,7,15,16,31,32,63,255};
    static const unsigned bits[] = {0,1,7,15,16,31,63,255};
    static const unsigned shifts[] = {X_SHL,X_SHR,X_SAR};
    unsigned cc = 2 + n % 2;
    n /= 2;
    b->shift = shifts[n % 3];
    n /= 3;
    b->bit = bits[n % 8];
    n /= 8;
    b->count = counts[n % 9];
    n /= 9;
    /* Skip the byte group in each scale, and the immediate/cc axes. */
    unsigned group = n / 8;
    indexed_operands(b, ((group + 1 + group / 3) * 8 + n % 8) * 8 * 16);
    b->cc = cc;
    XFix fix;
    XLabel end = {0};
    XCode c = x_init(b->code, sizeof b->code, &fix, 1);
    XRM slot = xs(b->reg, b->index, b->scale, b->disp);
    int offset = 512 + 19 * (int)b->scale + b->disp;
    x_shift(&c, b->shift, b->width, slot, b->count);
    b->next = c.n;
    x_bts(&c, b->width, slot, b->bit);
    b->move = c.n;
    x_cmov(&c, cc, b->width, X_R15, xip(&end, offset - 2 * PAGE));
    b->compare = c.n;
    x_alu(&c, X_CMP, 64, X_DX, xr(X_R15), 1);
    x_bind(&c, &end);
    if (!x_link(&c)) abort();
    b->size = c.n;
}
#endif
