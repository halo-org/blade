#include "extra.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(offsetof(Cpu,rflags)==136 && offsetof(Cpu,gpr)==0, "native layout");
extern const uint8_t scan[], compare[], copy_bytes[], copy_words[], copy_one[], put_byte[];
extern const uint8_t fill_words[], clear_c[], set_c[], sign_extend[], mark_bit[], clear_bit[];
extern void native_step(Cpu *, const uint8_t *);
static const struct { const uint8_t *code; unsigned n; } cases[] = {
    {scan,2}, {compare,2}, {copy_bytes,2}, {copy_words,3}, {copy_one,2},
    {put_byte,1}, {fill_words,3}, {clear_c,1}, {set_c,1}, {sign_extend,2},
    {mark_bit,6}, {clear_bit,6}
};
_Static_assert(sizeof(cases)/sizeof(*cases)==FORMS,"differential coverage");
static _Alignas(PAGE) uint8_t actual[PAGE];
static uint8_t shadow[2*PAGE], perm[2];
static X86 x;

static uint64_t random_word(void) {
    static uint64_t s = 173;
    s ^= s << 13; s ^= s >> 7; s ^= s << 17;
    return s;
}

static void differential(unsigned op, unsigned iteration) {
    unsigned n = cases[op].n;
    if (cases[op].code[n] != 0xc3) abort();
    memcpy(shadow+PAGE,cases[op].code,n);
    for (unsigned j=0; j<PAGE; j+=8) {
        uint64_t u = random_word();
        memcpy(actual+j,&u,8);
    }
    uint64_t base = (uintptr_t)actual;
    unsigned src = 1024, dst = iteration%3 ? 3072 : 1032;
    if (op == CMPSB_E && iteration%5==0) memcpy(actual+2944,actual+896,256);
    memcpy(shadow,actual,PAGE);
    Cpu hw = {.rip=base+PAGE, .rflags=0x202 | (random_word() & STATUS) | ((iteration&1)*DF)};
    hw.gpr[RAX] = op == BTS_Q || op == BTR_Q ? base+257+(iteration%8) : random_word();
    hw.gpr[RCX] = iteration%32;
    hw.gpr[RDX] = random_word();
    hw.gpr[RSI] = base+src;
    hw.gpr[RDI] = base+dst;
    if (op == SCASB_NE && iteration%3) hw.gpr[RAX] = actual[dst+(iteration&1 ? -4 : 4)];
    x.cpu = hw;
    x.defined = STATUS;
    Trace t = {0};
    native_step(&hw,cases[op].code);
    if (audited_step(&x,&t) != STEP || t.forms[op]!=1 || x.cpu.rip != hw.rip+n ||
        memcmp(shadow,actual,PAGE) || memcmp(hw.gpr,x.cpu.gpr,sizeof hw.gpr) ||
        ((x.cpu.rflags ^ hw.rflags) & (x.defined|DF))) {
        fprintf(stderr,"native mismatch form=%u trial=%u\n",op,iteration);
        exit(1);
    }
}

static void reject_faults(void) {
    Trace t = {0};
    x.cpu.rip = x.base+PAGE;
    /* No memory reference for a zero trip count. A second iteration
       reaching the adjacent RX page must trap before any write there. */
    memcpy(shadow+PAGE,copy_bytes,2);
    x.cpu.rflags = 0x202; x.cpu.gpr[RCX] = 0; x.cpu.gpr[RDI] = 0;
    if (audited_step(&x,&t) != STEP) abort();
    x.cpu.rip -= 2; x.cpu.gpr[RCX] = 2; x.cpu.gpr[RDI] = x.base+PAGE-1;
    x.cpu.gpr[RSI] = x.base;
    if (audited_step(&x,&t) != PAGE_FAULT || x.cpu.gpr[RCX]!=1 ||
        memcmp(shadow+PAGE,copy_bytes,2)) abort();
    shadow[PAGE] = 0x74; shadow[PAGE+1] = 0; /* JZ without defined ZF */
    x.defined = STATUS & ~ZF;
    if (audited_step(&x,&t) != GENERAL_PROTECTION || t.undefined_reads!=1) abort();
}

int main(void) {
    if (!x86_init(&x,(uintptr_t)actual,sizeof shadow,shadow,perm,(uintptr_t)actual)) return 1;
    perm[0] = MAPPED|READ|WRITE; perm[1] = MAPPED|READ|EXEC;
    enum { ROUNDS=1024 };
    for (int i=0;i<FORMS;i++) for (int j=0;j<ROUNDS;j++) differential(i,j);
    reject_faults();
    /* Bare and repeated MOVSQ share one mnemonic. */
    printf("extra_ops_modeled=%d extra_forms=%d native_comparisons=%d mismatches=0\n",FORMS-1,FORMS,FORMS*ROUNDS);
}
