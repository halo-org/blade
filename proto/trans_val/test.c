#define _POSIX_C_SOURCE 200809L
#include "tv.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef uint64_t U;
typedef U Kernel(U,U,U,U *);
#define COUNT(a) (sizeof(a)/sizeof((a)[0]))
#define CHECK(cond) do { if (!(cond)) { \
    fprintf(stderr,"line %d failed: %s\n", __LINE__, #cond); exit(1); } } while (0)
#define ALL(X) X(fold) X(scale) X(shl) X(combine) X(shr) X(bitmix) X(diff) \
    X(madd) X(submix) X(branch) X(equal) X(sign) X(choose) X(flip) X(load) \
    X(store) X(update) X(recur) X(spill) X(sum) X(walk) X(callee) X(inner) \
    X(outer) X(twice)
#define DECL(name) extern Kernel name; \
    extern const uint8_t __start_fn_##name[], __stop_fn_##name[];
ALL(DECL)

#define MIR(name, ...) static const TvOp mir_##name[] = { __VA_ARGS__ }
#define K(d,n) {TV_IMM,d,0,0,0,0,n}
#define B(op,d,a,b) {TV_##op,d,a,b,0,0,0}
#define I(op,d,a,k) {TV_##op,d,a,0,0,0,k}
#define BR(op,a,b,t) {TV_##op,0,a,b,0,0,t}
#define R(a) B(RET,0,a,0)
#define INDEX(i) I(SHL,4,i,3), B(ADD,4,4,3)
#define LOOP(live) {TV_LOOP,0,0,0,0,0,live}
#define DEC K(7,1), B(SUB,0,0,7)
#define AGAIN K(7,0), BR(BNE,0,7,0), R(1)
#define CALL(d,a,b) {TV_CALL,d,a,b,2,3,(uintptr_t)__start_fn_callee}
MIR(fold, K(4,12), K(5,2), B(MUL,4,4,5), K(5,4), B(ADD,4,4,5), B(ADD,4,4,0), R(4));
MIR(scale, K(4,5), B(MUL,4,0,4), B(ADD,4,4,1), R(4));
MIR(shl, K(4,32), B(MUL,4,0,4), R(4));
MIR(combine, K(4,24), B(MUL,4,0,4), R(4));
MIR(shr, I(SHR,4,0,13), R(4));
MIR(bitmix, B(XOR,4,0,1), B(AND,4,4,2), R(4));
MIR(diff, B(SUB,4,0,1), R(4));
MIR(madd, B(MUL,4,0,1), B(ADD,4,4,2), R(4));
MIR(submix, B(ADD,4,0,1), B(SUB,5,1,2), B(XOR,4,4,5), R(4));
MIR(branch, BR(BLT,0,1,3), B(ADD,4,0,1), R(4), B(MUL,4,0,1), R(4));
MIR(equal, BR(BEQ,0,1,4), K(4,21), B(ADD,4,4,2), R(4), K(4,3), B(MUL,4,4,0), R(4));
MIR(sign, BR(BNEG,0,0,3), B(ADD,4,0,1), R(4), I(SHR,4,2,2), R(4));
/* Reversed fallthrough and nontrivial address arithmetic are deliberate. */
MIR(choose, BR(BLT,0,1,3), B(SUB,4,2,0), R(4), B(MUL,4,1,2), R(4));
MIR(flip, BR(BGE,0,1,5), INDEX(1), B(LOAD,5,4,0), R(5), INDEX(0), B(LOAD,5,4,0), R(5));
MIR(load, K(4,2), B(ADD,4,4,0), INDEX(4), B(LOAD,5,4,0), R(5));
MIR(store, INDEX(0), B(STORE,0,4,1), R(2));
MIR(update, INDEX(0), B(LOAD,5,4,0), B(ADD,5,5,1), B(STORE,0,4,5), R(5));
MIR(recur, LOOP(7), K(4,9), B(MUL,1,1,4), B(ADD,1,1,2), DEC, AGAIN);
MIR(spill, LOOP(7), B(ADD,1,1,2), DEC, AGAIN);
MIR(sum, LOOP(11), DEC, INDEX(0), B(LOAD,5,4,0), B(ADD,1,1,5), AGAIN);
MIR(walk, LOOP(11), DEC, INDEX(0), B(LOAD,5,4,0), B(XOR,1,1,5), AGAIN);
MIR(callee, K(4,8), B(ADD,4,4,3), B(STORE,0,4,1), B(SUB,5,2,0), R(5));
MIR(inner, CALL(4,0,1), K(5,1), B(ADD,4,4,5), R(4));
MIR(outer, CALL(4,0,1), B(ADD,4,4,1), R(4));
MIR(twice, CALL(4,0,1), CALL(5,1,0), B(ADD,4,4,5), R(4));

typedef struct {
    const char *name;
    Kernel *fn;
    const uint8_t *start, *stop;
    TvMir mir;
    TvCode code;
    TvCert proof;
} Fixture;
#define FIX(name) {#name, name, __start_fn_##name, __stop_fn_##name, \
    {mir_##name, COUNT(mir_##name)}, {0}, {0}},
static Fixture corpus[] = { ALL(FIX) };
static Fixture *fixture(Kernel *fn) {
    for (size_t i = 0; i < COUNT(corpus); ++i)
        if (corpus[i].fn == fn) return corpus+i;
    abort();
}

/* Independent concrete evaluation, including the MIR of the callee. */
static U eval(TvMir mir, U a, U b, U c, U *p) {
    U v[TV_REGS] = {a,b,c,(uintptr_t)p};
    size_t pc = 0;
    for (unsigned n = 0; n < 2000; ++n) {
        CHECK(pc < mir.count);
        TvOp i = mir.ops[pc++];
        U x = v[i.a], y = v[i.b], *d = &v[i.dst];
        switch (i.op) {
        case TV_IMM: *d = i.imm; break;
        case TV_ADD: *d = x+y; break;
        case TV_SUB: *d = x-y; break;
        case TV_MUL: *d = x*y; break;
        case TV_AND: *d = x&y; break;
        case TV_OR: *d = x|y; break;
        case TV_XOR: *d = x^y; break;
        case TV_SHL: *d = x << (i.imm & 63); break;
        case TV_SHR: *d = x >> (i.imm & 63); break;
        case TV_LOAD: *d = *(U *)(uintptr_t)x; break;
        case TV_STORE: *(U *)(uintptr_t)x = y; break;
        case TV_CALL:
            CHECK(i.imm == (uintptr_t)__start_fn_callee);
            *d = eval(fixture(callee)->mir,x,y,v[i.c],(U *)(uintptr_t)v[i.d]);
            break;
        case TV_BEQ: if (x == y) pc = i.imm; break;
        case TV_BNE: if (x != y) pc = i.imm; break;
        case TV_BLT: if (x < y) pc = i.imm; break;
        case TV_BGE: if (x >= y) pc = i.imm; break;
        case TV_BNEG: if (x >> 63) pc = i.imm; break;
        case TV_JMP: pc = i.imm; break;
        case TV_LOOP: break;
        case TV_RET: return x;
        }
    }
    abort();
}
static U random_word(void) {
    static U seed = 17;
    seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17;
    return seed;
}
enum { TRIALS = 512 };
static void differential(Fixture *f) {
    const U edges[] = {0,1,2,UINT64_MAX,UINT64_MAX/2,UINT64_MAX/2+1};
    Kernel *fn = f->fn;
    for (unsigned n = 0; n < TRIALS; ++n) {
        U a = n < COUNT(edges) ? edges[n] : random_word();
        U b = n%4 ? random_word() : a;
        U c = random_word(), p[64], q[64];
        if (fn == recur || fn == spill || fn == sum || fn == walk) a = a%64 + 1;
        if (fn == flip || fn == load || fn == store || fn == update) a %= 62;
        if (fn == flip) b %= 64;
        for (size_t i = 0; i < COUNT(p); ++i) p[i] = q[i] = random_word();
        U expected = eval(f->mir,a,b,c,q);
        CHECK(fn(a,b,c,p) == expected && !memcmp(p,q,sizeof p));
    }
}

static void replay_tests(Fixture *f) {
    TvCert forged = f->proof;
    for (size_t j = 0; j < forged.size; ++j) {
        forged.bytes[j] ^= 128;
        CHECK(tv_check(f->mir,f->code,&forged));
        forged.bytes[j] ^= 128;
    }
    forged.size--;
    CHECK(tv_check(f->mir,f->code,&forged));
    forged.size += 2;
    CHECK(tv_check(f->mir,f->code,&forged));
    for (size_t n = 0; n < f->code.count; ++n) {
        TvCode truncated = f->code;
        truncated.count = n;
        CHECK(tv_prove(f->mir,truncated,&forged));
        CHECK(!forged.size && tv_check(f->mir,truncated,&f->proof));
    }
}

/* Edit actual compiled instruction bytes; the mutation must be present
 * and the decoder must understand it. Check the failure, not just status. */
typedef struct {
    const char *name;
    Kernel *fn;
    size_t n;
    uint8_t before[8], after[8];
    const char *reason;
} Mutation;
#define VALUE "event or value mismatch"
static const Mutation mutations[] = {
    {"wrong ZF producer", equal, 3, {0x48,0x39,0xf7}, {0x48,0x85,0xf7}, VALUE},
    {"clobber rbx", outer, 2, {0x5b,0xc3}, {0x5d,0xc3}, "callee-saved register"},
    {"off by one shift", shr, 3, {0xc1,0xe8,13}, {0xc1,0xe8,12}, VALUE},
    {"missing store", store, 4, {0x48,0x89,0x34,0xf9}, {0x90,0x90,0x90,0x90}, VALUE},
    {"inverted branch", branch, 1, {0x72}, {0x73}, VALUE},
    {"wrong load scale", load, 4, {0x48,0x8b,0x44,0xf9}, {0x48,0x8b,0x44,0xb9}, VALUE},
    {"wrong loop stride", recur, 4, {0x48,0x8d,0x04,0xc0}, {0x48,0x8d,0x04,0x80}, "loop relation"},
    {"incorrect stack slot", spill, 5, {0x48,0x89,0x44,0x24,8}, {0x48,0x89,0x44,0x24,0}, "loop relation"},
    {"unaligned call", inner, 4, {0x48,0x83,0xec,8}, {0x48,0x83,0xec,16}, "misaligned call"},
};
static void reject(Mutation t, TvCode code) {
    Fixture *f = fixture(t.fn);
    TvCert out;
    const char *reason = tv_prove(f->mir,code,&out);
    fprintf(stdout,"reject %-22s %s\n", t.name, reason ? reason : "ACCEPTED");
    CHECK(reason && !strcmp(reason,t.reason));
    CHECK(!out.size && tv_check(f->mir,code,&f->proof));
}
static void mutation_tests(void) {
    uint8_t bytes[512];
    for (size_t i = 0; i < COUNT(mutations); ++i) {
        Mutation t = mutations[i];
        TvCode code = fixture(t.fn)->code;
        CHECK(code.count <= sizeof bytes);
        memcpy(bytes,code.bytes,code.count);
        size_t j = 0;
        while (j + t.n <= code.count && memcmp(bytes+j,t.before,t.n)) ++j;
        CHECK(j + t.n <= code.count);
        memcpy(bytes+j,t.after,t.n);
        code.bytes = bytes;
        reject(t,code);
    }
    TvCode code = fixture(inner)->code;
    CHECK(code.count <= sizeof bytes && code.count >= 9 && code.bytes[4] == 0xe8);
    memcpy(bytes,code.bytes,code.count);
    bytes[5] ^= 1;
    code.bytes = bytes;
    reject((Mutation){.fn=inner,.name="wrong call target",.reason="call target"},code);
}
static void boundary_tests(void) {
    static const TvOp identity[] = {R(0)};
    TvMir mir = {identity,1};
    TvCert proof;
    static const uint8_t code[][8] = {
        {0x48,0x89,0xf8,0x5b,0xc3},             /* pop return address */
        {0x48,0x89,0x3c,0x24,0x48,0x89,0xf8,0xc3}, /* overwrite return address */
        {0x48,0x89,0xfc,0x48,0x89,0xf8,0xc3},   /* arbitrary stack pointer */
        {0x48,0x89,0xf8,0x53,0xc3},             /* unbalanced stack */
        {0x75,0x02,0x48,0x89,0xf8,0xc3},        /* uninitialized flags */
        {0xeb,0xfe}, {0xeb,0x7f}, {0x0f,0x0b}, /* bad CFG, unsupported */
    };
    for (size_t j = 0; j < COUNT(code); ++j)
        CHECK(tv_prove(mir,(TvCode){code[j],8,0},&proof));
    /* cmp b,a; ja take-a; mov rax,b; jmp done; take-a: mov rax,a; done: ret */
    const uint8_t near[] = {0x48,0x39,0xfe, 0x0f,0x87,8,0,0,0, 0x48,0x89,0xf0,
                            0xe9,3,0,0,0, 0x48,0x89,0xf8, 0xc3};
    const TvOp min[] = {BR(BLT,0,1,2),R(1),R(0)};
    mir = (TvMir){min,COUNT(min)};
    TvCode jumps = {near,COUNT(near),0};
    CHECK(!tv_prove(mir,jumps,&proof) && !tv_check(mir,jumps,&proof));
    proof.size = sizeof proof.bytes + 1;
    CHECK(tv_check(mir,jumps,&proof));
    const TvOp spin[] = {LOOP(0),BR(JMP,0,0,0)};
    const uint8_t dead[] = {0x90,0xeb,0xfd};
    CHECK(tv_prove((TvMir){spin,COUNT(spin)},(TvCode){dead,COUNT(dead),0},&proof));

    Fixture *f = fixture(spill);
    TvOp bad[COUNT(mir_spill)];
    memcpy(bad,mir_spill,sizeof bad);
    bad[0].imm = 1; /* hide live values from induction */
    TvMir invalid = {bad,COUNT(bad)};
    CHECK(tv_prove(invalid,f->code,&proof) && tv_check(invalid,f->code,&f->proof));
}
static double now_ms(void) {
    struct timespec t;
    CHECK(!clock_gettime(CLOCK_MONOTONIC,&t));
    return t.tv_sec*1000.0 + t.tv_nsec*1e-6;
}
static void bench(void) {
    enum { RUNS = 10000 };
    TvCert cert;
    double start = now_ms();
    for (unsigned n = 0; n < RUNS; ++n)
        for (size_t i = 0; i < COUNT(corpus); ++i) {
            Fixture *f = &corpus[i];
            CHECK(!tv_prove(f->mir,f->code,&cert));
            CHECK(!tv_check(f->mir,f->code,&cert));
        }
    double elapsed = now_ms() - start;
    printf("validations=%zu avg_validate_ms=%.9f (prove + replay)\n",
           RUNS*COUNT(corpus), elapsed/(RUNS*COUNT(corpus)));
}
int main(int argc, char **argv) {
    size_t total = 0;
    for (size_t i = 0; i < COUNT(corpus); ++i) {
        Fixture *f = &corpus[i];
        f->code = (TvCode){f->start,(uintptr_t)f->stop-(uintptr_t)f->start,(uintptr_t)f->start};
        const char *err = tv_prove(f->mir,f->code,&f->proof);
        if (!err) err = tv_check(f->mir,f->code,&f->proof);
        if (err) { fprintf(stderr,"%s: %s\n", f->name,err); return 1; }
        replay_tests(f);
        differential(f);
        total += f->proof.size;
    }
    mutation_tests();
    boundary_tests();
    printf("valid_fns_proven=%zu/%zu miscompilations_caught=%zu/%zu native_cases=%zu cert_bytes=%zu\n",
           COUNT(corpus),COUNT(corpus),COUNT(mutations)+1,COUNT(mutations)+1,
           TRIALS*COUNT(corpus),total);
    if (argc == 2 && !strcmp(argv[1],"--bench")) bench();
    return 0;
}
