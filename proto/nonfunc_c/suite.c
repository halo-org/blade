#define _POSIX_C_SOURCE 200809L
#include "nf.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define BIT(r) (1u<<(r))
#define INST(x) { .op=x }
#define J(op_,target) { .op=op_,.imm=target }
#define R(op_,d_,s_) { .op=op_,.d=d_,.s=s_ }
#define ARG(op_,d_,imm_) { .op=op_,.d=d_,.imm=imm_ }
#define CHECK(cond) do { if (!(cond)) { fprintf(stderr,"line %d: %s\n",__LINE__,#cond); exit(1); } } while (0)
#define EXPECT(expr,err) expect((expr),(err),__LINE__)
static unsigned pos,neg,verified,caught;
static Scratch scratch;
static Report result;
static Program machine;

static void expect(Error got, Error wanted, int line) {
    if (wanted==OK) { ++pos; verified+=got==OK; }
    else { ++neg; caught+=got==wanted; }
    if (got!=wanted) {
        fprintf(stderr,"line %d: got error %d, expected %d\n",line,got,wanted);
        exit(1);
    }
}

static void check_cost(Cost c, uint64_t stack, uint64_t work, uint64_t heap) {
    CHECK(c.stack==stack && c.work==work && c.heap==heap);
}

static const Type types[]={
    {ATOM,0,0}, {REF,1,0}, {REF,0,0}, {PRODUCT,0,1}, {SUM,0,2},
    {ARROW,0,1}, {ARROW,1,0}, {ARROW,6,0}, {PRODUCT,6,1}
};
static const uint8_t roots[]={3,4};
static void positivity_tests(void) {
    uint8_t defs[]={5,4};
    size_t n=sizeof types/sizeof *types;
    EXPECT(positive(types,n,roots,2),OK);
    EXPECT(positive(types,n,defs,2),OK);
    for (unsigned i=6; i<=8; ++i) {
        defs[0]=(uint8_t)i;
        EXPECT(positive(types,n,defs,2),NEGATIVE);
    }
    defs[1]=0; /* negative but not recursive */
    EXPECT(positive(types,n,defs,2),OK);
    EXPECT(positive(types,1,defs,2),BAD_TYPE);
    Type cyclic={ARROW,0,0};
    EXPECT(positive(&cyclic,1,defs,2),BAD_TYPE);
    EXPECT(positive(types,n,defs,TYPES+1),BAD_TYPE);
}

/* A ranked traversal with an allocation and a private data selection per
   node. Rank is a public natural argument, not a trusted recursion cap. */
static const Program traversal={.n=2,.rank=RANK,.fn={
    {.n=6,.locals=24,.secret=BIT(BX),.code={
        ARG(GUARD,1,5), J(ALLOC,16), J(CALL,1), ARG(CALL,1,0), J(WORK,3), INST(RETURN)}},
    {.n=5,.locals=8,.code={
        {LOAD,AX,DI,SI,0}, R(COPY,CX,AX), R(COMPARE,AX,CX), R(SELECT,DX,SI), INST(RETURN)}}
}};

static Error mir(const Program *p) { return analyze(p,0,&scratch,&result); }

static void resource_tests(void) {
    EXPECT(mir(&traversal),OK);
    for (unsigned n=0; n<=RANK; ++n) {
        check_cost(scratch.table[n][0].cost,32*(n+1),2+14*n,16*n);
        check_cost(scratch.table[n][1].cost,16,5,0);
    }
    Cost max=result.max[0];
    check_cost(max,544,226,256);
    EXPECT(fits(max,max),OK);
    EXPECT(fits(max,(Cost){543,226,256}),STACK_LIMIT);
    EXPECT(fits(max,(Cost){544,225,256}),WORK_LIMIT);
    EXPECT(fits(max,(Cost){544,226,255}),HEAP_LIMIT);
    Program p=traversal;
    p.fn[0].code[0]=(Inst)INST(NOP);
    EXPECT(mir(&p),UNBOUNDED);
    p=traversal;
    p.fn[0].code[3].d=0;
    EXPECT(mir(&p),NONDECREASING);
    p.fn[0].code[3].d=2;
    EXPECT(mir(&p),UNBOUNDED);
    p=traversal;
    p.fn[0].code[0].imm=0;
    EXPECT(mir(&p),NONDECREASING);
    p.fn[0].code[0].imm=999;
    EXPECT(mir(&p),BAD_MIR);
    p=traversal;
    p.fn[0].code[2].imm=FN;
    EXPECT(mir(&p),BAD_CALL);
    p=traversal;
    p.fn[0].secret=BIT(DI);
    EXPECT(mir(&p),SECRET_ADDRESS); /* propagated through call */
    p=traversal;
    p.fn[0].code[3]=(Inst)R(COMPARE,DX,AX);
    p.fn[0].code[4]=(Inst)J(BRANCH,5);
    EXPECT(mir(&p),SECRET_BRANCH); /* propagated through return */

    Program mutual={.n=2,.rank=RANK,.fn={
        {.n=2,.locals=8,.code={J(CALL,1),INST(RETURN)}},
        {.n=3,.code={ARG(GUARD,1,2),ARG(CALL,1,0),INST(RETURN)}}}};
    EXPECT(mir(&mutual),OK);
    for (unsigned n=0; n<=RANK; ++n) check_cost(scratch.table[n][0].cost,24*(n+1),4+5*n,0);
    mutual.fn[1].code[1].d=0;
    EXPECT(mir(&mutual),NONDECREASING);

    Program huge={.n=1,.rank=RANK,.fn={{.n=18}}};
    huge.fn[0].code[0]=(Inst)ARG(GUARD,1,17);
    for (unsigned i=1; i<17; ++i) huge.fn[0].code[i]=(Inst)ARG(CALL,1,0);
    huge.fn[0].code[17]=(Inst)INST(RETURN);
    EXPECT(mir(&huge),OVERFLOW);
}

/* Independent concrete executions of bounded recursive call trees. */
static void simulate(const Program *p, unsigned id, unsigned rank,
                     uint64_t live, Cost *count) {
    const Function *f=&p->fn[id];
    live+=f->locals+8;
    if (live>count->stack) count->stack=live;
    unsigned i=0;
    for (;;) {
        Inst a=f->code[i++];
        ++count->work;
        if (a.op==RETURN) return;
        if (a.op==GUARD && rank<a.d) i=a.imm;
        if (a.op==CALL) simulate(p,a.imm,rank-a.d,live,count);
        if (a.op==ALLOC) count->heap+=a.imm;
        if (a.op==WORK) count->work+=a.imm;
    }
}

static void differential(void) {
    Program p={.n=2,.rank=10,.fn={
        {.n=6,.code={ARG(GUARD,1,5),ARG(CALL,1,0),J(CALL,1),ARG(CALL,1,0),J(WORK,0),INST(RETURN)}},
        {.n=2,.code={J(ALLOC,0),INST(RETURN)}}}};
    for (unsigned i=1; i<=24; ++i) {
        p.fn[0].locals=8*(i%5);
        p.fn[1].locals=8*(i%13);
        p.fn[0].code[0].d=p.fn[0].code[3].d=(uint8_t)(1+i%3);
        p.fn[0].code[4].imm=17*i;
        p.fn[1].code[0].imm=32*i;
        EXPECT(mir(&p),OK);
        for (unsigned r=0; r<=p.rank; ++r) {
            Cost c={0};
            simulate(&p,0,r,0,&c);
            check_cost(scratch.table[r][0].cost,c.stack,c.work,c.heap);
        }
    }
}

static void flow_tests(void) {
    Program p={.n=1,.fn={{.n=6,.locals=8,.secret=BIT(DI),.code={
        R(COMPARE,AX,CX),J(BRANCH,4),J(ALLOC,24),J(JUMP,5),J(WORK,100),INST(RETURN)}}}};
    EXPECT(mir(&p),OK);
    check_cost(result.max[0],16,104,24);
    Inst *c=p.fn[0].code;
    c[0].d=DI;
    EXPECT(mir(&p),SECRET_BRANCH);
    c[0]=(Inst)ARG(SPILL,DI,0);
    c[1]=(Inst)ARG(RESTORE,AX,0);
    c[2]=(Inst)R(COMPARE,AX,CX);
    c[3]=(Inst)J(BRANCH,5);
    EXPECT(mir(&p),SECRET_BRANCH);
    c[2]=(Inst)R(ZERO,AX,0);
    EXPECT(mir(&p),OK);
    c[1].imm=1;
    EXPECT(mir(&p),BAD_FRAME);
    c[1].imm=0;
    c[2]=(Inst)R(DIVIDE,0,BX);
    EXPECT(mir(&p),SECRET_BRANCH); /* undefined flags after divide */
    c[3]=(Inst)INST(NOP);
    EXPECT(mir(&p),SECRET_DIVIDE);
    c[2]=(Inst){LOAD,CX,SI,AX,0};
    EXPECT(mir(&p),SECRET_ADDRESS);
    c[0]=(Inst)R(COMPARE,AX,CX);
    c[1]=(Inst)J(BRANCH,3);
    c[2]=(Inst)R(COPY,CX,DI);
    c[3]=(Inst)R(COMPARE,AX,CX);
    c[4]=(Inst)J(BRANCH,5);
    EXPECT(mir(&p),SECRET_BRANCH); /* taint join */
    c[3].s=REGS;
    EXPECT(mir(&p),BAD_MIR);
    p.rank=RANK+1;
    EXPECT(mir(&p),BAD_MIR);
}

extern uint64_t nf_select(uint64_t x, uint64_t y);
extern const uint8_t nf_begin[], nf_leaf[], nf_end[];
static Span spans[2];
static size_t code_size;
static Error raw(const uint8_t *bytes, size_t len, const Span *parts, size_t count) {
    Error e=decode(bytes,len,parts,count,&machine);
    return e ? e : analyze(&machine,1,&scratch,&result);
}

static Error single(const uint8_t *bytes, size_t len, uint16_t secrets) {
    Span s={0,(unsigned)len,secrets};
    return raw(bytes,len,&s,1);
}

#define HEAD(n) 0x55,0x48,0x89,0xe5,0x48,0x83,0xec,n
#define TAIL 0xc9,0xc3
#define CODE(test,secret,...) do { \
    const uint8_t code[]={HEAD(16),__VA_ARGS__,TAIL}; \
    EXPECT(single(code,sizeof code,secret),test); \
} while (0)

static void machine_tests(void) {
    code_size=(uintptr_t)nf_end-(uintptr_t)nf_begin;
    unsigned leaf=(unsigned)((uintptr_t)nf_leaf-(uintptr_t)nf_begin);
    spans[0]=(Span){0,leaf,BIT(DI)|BIT(SI)};
    spans[1]=(Span){leaf,(unsigned)code_size-leaf,BIT(DI)|BIT(SI)};
    EXPECT(raw(nf_begin,code_size,spans,2),OK);
    check_cost(result.max[0],80,16,0);
    check_cost(result.max[1],48,7,0);
    for (unsigned i=0; i<256; ++i) {
        uint64_t x=UINT64_C(0x1122334455667788)*i;
        uint64_t y=UINT64_C(0x0101010101010101)*i;
        CHECK(nf_select(x,y)==(x & ~y));
    }
    uint8_t copy[BYTES];
    CHECK(code_size<sizeof copy);
    memcpy(copy,nf_begin,code_size);
    copy[7]=0; /* frame no longer contains the spill */
    EXPECT(raw(copy,code_size,spans,2),BAD_FRAME);
    copy[7]=16;
    copy[13]++; /* call into middle of leaf */
    EXPECT(raw(copy,code_size,spans,2),BAD_CALL);
    copy[13]--;
    copy[leaf-1]=0x90;
    EXPECT(raw(copy,code_size,spans,2),BAD_FRAME);
    EXPECT(raw(nf_begin,code_size-1,spans,2),BAD_CODE);

    /* Same public-path work in both arms. */
    CODE(OK,0,0x48,0x39,0xf7,0x74,3,0x90,0xeb,2,0x90,0x90);
    check_cost(result.max[0],32,9,0);
    CODE(SECRET_BRANCH,BIT(DI),0x48,0x39,0xf7,0x74,3,0x90,0xeb,2,0x90,0x90);
    CODE(INEXACT,0,0x48,0x39,0xf7,0x74,1,0x90);
    CODE(OK,BIT(AX),0x48,0x85,0xc0,0x48,0x0f,0x44,0xce); /* CMOV */
    CODE(SECRET_BRANCH,BIT(AX),0x48,0x85,0xc0,0x48,0x0f,0x44,0xce,0x48,0x85,0xc9,0x75,0);
    CODE(SECRET_BRANCH,BIT(DI),0x48,0x89,0x7d,0xf8,0x48,0x8b,0x45,0xf8,0x48,0x85,0xc0,0x74,0);
    CODE(OK,BIT(AX),0x48,0x31,0xc0,0x74,0);
    CODE(OK,0,0x48,0x8b,0x04,0xcf);
    CODE(SECRET_ADDRESS,BIT(DI),0x48,0x8b,0x04,0xcf);
    CODE(SECRET_ADDRESS,BIT(CX),0x48,0x8b,0x04,0xcf);
    CODE(SECRET_BRANCH,0,0x48,0x8b,0x04,0xcf,0x48,0x85,0xc0,0x74,0);
    CODE(OK,0,0x48,0xf7,0xf1);
    CODE(SECRET_DIVIDE,BIT(AX),0x48,0xf7,0xf1);
    CODE(SECRET_DIVIDE,BIT(DX),0x48,0xf7,0xf1);
    CODE(SECRET_DIVIDE,BIT(CX),0x48,0xf7,0xf9);
    CODE(OK,0,0x4d,0x8d,0xbf,0x80,0,0,0);
    check_cost(result.max[0],32,6,128);
    CODE(BAD_FRAME,0,0x48,0x89,0xc4); /* dynamic rsp */
    CODE(BAD_FRAME,0,0x48,0x89,0x7d,0); /* saved rbp */
    CODE(NONDECREASING,0,0xeb,0xfe);
    CODE(NONDECREASING,0,0xe8,0xf3,0xff,0xff,0xff);
    CODE(BAD_CODE,0,0x74,1,0x48,0x89,0xd8);
    CODE(BAD_CODE,0,0xff,0xd0); /* indirect call */
    CODE(BAD_CODE,0,0x48,0x06,0xc0);
    CODE(BAD_CODE,0,0xe8,0,0);
    CODE(BAD_CODE,0,0x48,0x8b,4);
    CODE(BAD_CODE,0,0x48,0x0f,0x44);
    const uint8_t inter[]={HEAD(0),0xe8,2,0,0,0,TAIL,HEAD(0),0x48,0x85,0xff,0x74,0,TAIL};
    Span calls[]={{0,15,BIT(DI)},{15,15,0}};
    EXPECT(raw(inter,sizeof inter,calls,2),SECRET_BRANCH);
}

static void wal_tests(void) {
    /* Differential oracles: transaction/replay cuts from T16 crash.py. */
    const unsigned commit[]={14,22,38,70,134,262,518,1030};
    const unsigned replay[]={16,40,106,292,826,2380,6946,20452};
    Cuts c;
    for (unsigned n=1; n<=8; ++n) {
        EXPECT(wal(n,ALL_SYNC,&c),OK);
        CHECK(c.commit==commit[n-1] && c.recovery==replay[n-1] && c.images==(2u<<n)+1);
        for (unsigned mask=0; mask<ALL_SYNC; ++mask) EXPECT(wal(n,mask,&c),BAD_LOG);
    }
    EXPECT(wal(0,ALL_SYNC,&c),BAD_LOG);
    EXPECT(wal(9,ALL_SYNC,&c),BAD_LOG);
}

static uint64_t now(void) {
    struct timespec ts;
    CHECK(clock_gettime(CLOCK_MONOTONIC,&ts)==0);
    return (uint64_t)ts.tv_sec*1000000000u + (uint64_t)ts.tv_nsec;
}

static double median_ns(int journal) {
    enum { RUNS=15 };
    unsigned reps=journal ? 128 : 2000;
    uint64_t samples[RUNS];
    for (unsigned i=0; i<RUNS; ++i) {
        uint64_t start=now();
        for (unsigned r=0; r<reps; ++r) {
            if (journal) {
                Cuts c;
                CHECK(wal(8,ALL_SYNC,&c)==OK && c.commit+c.recovery==21482);
            } else {
                CHECK(positive(types,sizeof types/sizeof *types,roots,2)==OK);
                CHECK(mir(&traversal)==OK && result.max[0].stack==544);
                CHECK(raw(nf_begin,code_size,spans,2)==OK && result.max[0].stack==80);
            }
        }
        uint64_t dt=now()-start;
        unsigned j=i;
        while (j && samples[j-1]>dt) { samples[j]=samples[j-1]; --j; }
        samples[j]=dt;
    }
    return (double)samples[RUNS/2]/reps;
}

int main(int argc, char **argv) {
    positivity_tests();
    resource_tests();
    differential();
    flow_tests();
    machine_tests();
    wal_tests();
    printf("positive=%u negative=%u positive_verified_pct=%.2f negative_mutants_caught_pct=%.2f\n",
           pos,neg,100.0*verified/pos,100.0*caught/neg);
    if (argc==2 && !strcmp(argv[1],"bench")) {
        printf("verify_us_per_fn=%.6f\n",median_ns(0)/(1000*(traversal.n+2)));
        printf("wal_states_per_ms=%.6f\n",21482e6/median_ns(1));
    }
    return 0;
}
