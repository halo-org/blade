#include "emit.h"

/* Batch Hoare's two scans. Store the offset unconditionally, then use
 * borrow to advance the count only for a misplaced element. Unconsumed
 * offsets persist when the other side exhausts its block first. */
static void collect(int right, int b) {
    XLabel *pending = label();
    int count = right ? R11 : R10;
    alu(X_TEST, count, count);
    jump(X_NE, pending);
    for (int i = 0; i < b; i++) {
        /* At iteration i, count <= i < b, even for duplicate keys. */
        x_imm(&code, X_MOV, 8, xs(SP, count, 1, right ? b : 0), i);
        if (right) x_alu(&code, X_CMP, 64, AX, xm(R9, 8 * (i - b)), 0);
        else x_alu(&code, X_CMP, 64, AX, xm(R8, 8 * i), 1);
        x_imm(&code, X_SBB, 32, xr(count), -1);
    }
    bind(pending);
}

static void blocks(int b) {
    XLabel *loop = label(), *tail = label(), *swap = label();
    XLabel *retire = label(), *retire_right = label();
    add(SP, -2 * b);
    clear(R10);
    clear(R11);
    bind(loop);
    /* [R8,R8+8b) and [R9-8b,R9) are disjoint within the active range. */
    lea(CX, xm(R8, 16 * b));
    cmp(CX, R9);
    jump(X_A, tail);
    collect(0, b);
    collect(1, b);
    mov(CX, R10);
    cmp(CX, R11);
    cmov(X_A, CX, R11);
    alu(X_TEST, CX, CX);
    near(X_E, retire);
    bind(swap);
    add(R10, -1);
    add(R11, -1);
    x_extend(&code, 0, 32, R12, 8, xs(SP, R10, 1, 0));
    x_extend(&code, 0, 32, R13, 8, xs(SP, R11, 1, b));
    XRM l = xs(R8, R12, 8, 0), r = xs(R9, R13, 8, -8 * b);
    load(DX, l);
    load(BX, r);
    store(l, BX);
    store(r, DX);
    add(CX, -1);
    near(X_NE, swap);
    /* min(left,right) swaps exhaust at least one list. Only retire
     * blocks whose entries all satisfy their respective <= or >=. */
    bind(retire);
    alu(X_TEST, R10, R10);
    near(X_NE, retire_right);
    add(R8, 8 * b);
    bind(retire_right);
    alu(X_TEST, R11, R11);
    jump(X_NE, loop);
    add(R9, -8 * b);
    jump(X_JMP, loop);
    bind(tail);
    add(SP, 2 * b);
}

static void partition(unsigned block) {
    /* Clamp middle to [min(first,last),max(first,last)]. Thus there are
     * at least two entries <= pivot and two >= pivot, counting equals. */
    x_shift(&code, X_SHR, 64, xr(CX), 4);
    load(DX, xs(DI, CX, 8, 0));
    load(AX, xm(DI, 0));
    load(BX, xm(SI, -8));
    mov(CX, AX);
    cmp(AX, BX);
    cmov(X_A, AX, BX);
    cmov(X_A, BX, CX);
    /* Order the endpoints. They now guard both residual scans even if
     * every key equals the pivot, so neither scan needs a bounds test. */
    store(xm(DI, 0), AX);
    store(xm(SI, -8), BX);
    cmp(AX, DX);
    cmov(X_B, AX, DX);
    cmp(AX, BX);
    cmov(X_A, AX, BX);
    lea(R8, xm(DI, 8));
    lea(R9, xm(SI, -8));
    if (block) blocks(block);

    /* [DI,R8) <= pivot <= [R9,SI). Each is nonempty. A swap retires
     * two more entries. On crossing, R8 is a strict interior split. */
    XLabel *advance = label();
    XLabel *left = label(), *right = label(), *done = label();
    bind(left);
    load(BX, xm(R8, 0));
    cmp(BX, AX);
    near(X_B, advance);
    bind(right);
    add(R9, -8);
    load(DX, xm(R9, 0));
    cmp(DX, AX);
    near(X_A, right);
    cmp(R8, R9);
    near(X_AE, done);
    store(xm(R8, 0), DX);
    store(xm(R9, 0), BX);
    bind(advance);
    add(R8, 8);
    near(X_JMP, left);
    bind(done);
}

static void insertion(void) {
    XLabel *outer = label(), *shift = label(), *insert = label(), *end = label();
    mov(R8, DI);
    bind(outer);
    add(R8, 8);
    cmp(R8, SI);
    near(X_AE, end);
    load(BX, xm(R8, 0));
    mov(R9, R8);
    bind(shift);
    load(AX, xm(R9, -8));
    cmp(AX, BX);
    near(X_BE, insert);
    store(xm(R9, 0), AX);
    add(R9, -8);
    cmp(R9, DI);
    near(X_A, shift);
    bind(insert);
    store(xm(R9, 0), BX);
    near(X_JMP, outer);
    bind(end);
    ret();
}

void emit_sort(unsigned cutoff, unsigned block) {
    XLabel *top = label(), *small = label(), *right = label(), *call = label();
    bind(top);
    mov(CX, SI);
    alu(X_SUB, CX, DI);
    x_imm(&code, X_CMP, 64, xr(CX), 8 * cutoff);
    jump(X_BE, small);
    partition(block);
    /* The recursive child has at most floor(n/2) elements. Save the
     * larger range and loop on it, bounding stack depth by log2(n). */
    mov(CX, R8);
    alu(X_SUB, CX, DI);
    mov(DX, SI);
    alu(X_SUB, DX, R8);
    cmp(CX, DX);
    near(X_A, right);
    x_stack(&code, 0, 64, xr(SI));
    x_stack(&code, 0, 64, xr(R8));
    mov(SI, R8);
    near(X_JMP, call);
    bind(right);
    x_stack(&code, 0, 64, xr(R8));
    x_stack(&code, 0, 64, xr(DI));
    mov(DI, R8);
    bind(call);
    jump(X_CALL, top);
    x_stack(&code, 1, 64, xr(DI));
    x_stack(&code, 1, 64, xr(SI));
    jump(X_JMP, top);
    bind(small);
    insertion();
}
