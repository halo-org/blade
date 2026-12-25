#define _POSIX_C_SOURCE 200809L
#include "tv.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CHECK(cond) do { if (!(cond)) { \
    fprintf(stderr,"line %d failed: %s\n", __LINE__, #cond); exit(1); } } while (0)
#include "corpus.h"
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
    for (size_t i=0; i<COUNT(corpus); ++i) if (corpus[i].fn == fn) return &corpus[i];
    abort();
}

/* Independent concrete semantics. Every memory event checks the slice
 * ownership premise before touching the host memory of a test instance. */
static int contains(TvSlice *caps, size_t n, U start, U width, int write) {
    for (size_t i=0; i<n; ++i)
        if ((!write || caps[i].writable) && caps[i].size >= width && start >= caps[i].base &&
            start-caps[i].base <= caps[i].size-width) return 1;
    return 0;
}
static U eval(TvMir mir, U a, U b, U c, U p, TvSlice *caps, size_t n) {
    U v[TV_REGS] = {a,b,c,p};
    size_t pc = 0;
    for (unsigned steps=0; steps<100000; ++steps) {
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
        case TV_SHL: *d = x << (i.imm&63); break;
        case TV_SHR: *d = x >> (i.imm&63); break;
        case TV_ADD32: *d = (uint32_t)(x+y); break;
        case TV_AND32: *d = (uint32_t)(x&y); break;
        case TV_XOR32: *d = (uint32_t)(x^y); break;
        case TV_NOT32: *d = (uint32_t)~x; break;
        case TV_ROR32: {
            unsigned k = i.imm & 31;
            *d = (uint32_t)x >> k | (uint32_t)x << ((32-k)&31); break;
        }
        case TV_LOAD: case TV_LOAD8: case TV_LOAD32: {
            size_t width = i.op == TV_LOAD ? 8 : i.op == TV_LOAD32 ? 4 : 1;
            CHECK(contains(caps,n,x,width,0));
            *d = 0;
            memcpy(d,(void *)(uintptr_t)x,width);
            break;
        }
        case TV_STORE: case TV_STORE8: case TV_STORE32: {
            size_t width = i.op == TV_STORE ? 8 : i.op == TV_STORE32 ? 4 : 1;
            CHECK(contains(caps,n,x,width,1));
            memcpy((void *)(uintptr_t)x,&y,width);
            break;
        }
        case TV_CALL:
            CHECK(i.imm == (uintptr_t)__start_fn_callee);
            *d = eval(fixture(callee)->mir,x,y,v[i.c],v[i.d],caps,n);
            break;
        case TV_BEQ: if (x == y) pc = i.imm; break;
        case TV_BNE: if (x != y) pc = i.imm; break;
        case TV_BLT: if (x < y) pc = i.imm; break;
        case TV_BGE: if (x >= y) pc = i.imm; break;
        case TV_BNEG: if (x >> 63) pc = i.imm; break;
        case TV_JMP: pc = i.imm; break;
        case TV_LOOP: case TV_LINK: break;
        case TV_RET: return x;
        }
    }
    abort();
}
static U random_word(void) {
    static U seed = 551;
    seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17;
    return seed;
}
enum { TRIALS = 512, BYTES = 256 };
static void differential(Fixture *f) {
    const U edges[] = {0,1,2,UINT64_MAX,UINT64_MAX/2,UINT64_MAX/2+1};
    Kernel *fn = f->fn;
    Byte *p=malloc(BYTES), *q=malloc(BYTES), *src=malloc(BYTES);
    CHECK(p && q && src);
    for (unsigned trial=0; trial<TRIALS; ++trial) {
        U a=trial<COUNT(edges) ? edges[trial] : random_word();
        U b=trial%4 ? random_word() : a, c=random_word();
        for (unsigned i=0; i<BYTES; ++i) {
            p[i]=q[i]=(Byte)random_word();
            src[i]=(Byte)random_word();
        }
        if (fn==copy8 || fn==scan || fn==spill || fn==partition || fn==step_sum || fn==step_xor)
            a=a%BYTES+1;
        if (fn==lexer) {
            a=a%BYTES+1;
            for (unsigned j=0; j<a; ++j) p[j]=q[j]='0'+p[j]%10;
            if (trial%2) p[a/2]=q[a/2]=':';
        }
        if (fn==record_at) a %= BYTES/24;
        if (fn==exchange) { a%=BYTES; b%=BYTES; }
        if (fn==copy8) b=(uintptr_t)src;
        if (fn==scan || fn==partition) { b%=256; c=a; }
        if (fn==search) {
            for (unsigned j=0;j<BYTES;++j) p[j]=q[j]=j/2;
            a%=128; b=128+b%129; c%=130;
        }
        if (fn==scaled || fn==slots || fn==calls) a=a%64+1;
        if (fn==matrix || fn==nested || fn==twoloops) { a=a%12+1; c=c%21+1; }
        TvSlice caps[] = {{(uintptr_t)q,BYTES,1},{(uintptr_t)src,BYTES,0}};
        U rsp;
        __asm__ volatile ("mov %%rsp,%0" : "=r"(rsp));
        CHECK(tv_separate(rsp-8,1024,caps,COUNT(caps)));
        U expected=eval(f->mir,a,b,c,(uintptr_t)q,caps,COUNT(caps));
        caps[0].base=(uintptr_t)p;
        TvEntry entry={rsp-8,1024,caps,COUNT(caps)};
        CHECK(!tv_check_entry(f->mir,f->code,&f->proof,entry));
        CHECK(fn(a,b,c,p)==expected && !memcmp(p,q,BYTES));
    }
    free(p); free(q); free(src);
}

/* Alter real machine instructions without changing their lengths. Each
 * mutant must fail fresh proof search AND replay of the original proof. */
typedef struct {
    Kernel *fn;
    size_t pos;
    Byte before, after;
} Mutation;
static const Mutation mutants[] = {
    {record,0x07,16,17},              /* tag field */
    {record_at,0x03,0x7f,0xbf},       /* record stride */
    {copy8,0x15,0x39,0x79},           /* destination addressing mode */
    {exchange,0x0f,0x01,0x11},        /* store wrong loaded value */
    {scan,0x28,1,2},                  /* skip a byte */
    {partition,0x4d,0x72,0x73},       /* inverted comparison */
    {partition,0x5f,0x88,0x89},       /* byte store widened to dword */
    {search,0x2f,0xea,0xe2},          /* left shift midpoint */
    {step_sum,0x16,1,2},              /* wrong strength-reduced stride */
    {step_xor,0x18,0x31,0x01},        /* addition instead of xor */
    {matrix,0x13,1,2},                /* inner loop extent */
    {fold,0x03,0xbf,0x7f},            /* wrong LEA multiplier */
    {round256,0x16,4,8},              /* wrong load offset */
    {nested,0x23,0xc0,0x80},          /* inner recurrence */
    {nested,0x30,1,2},                /* outer loop counter */
    {twoloops,0x2b,0x75,0x74},        /* second latch */
    {fold2,0x03,0x34,0x33},           /* bad folded constant */
    {scaled,0x27,24,23},              /* induction update */
    {spill,0x3e,8,0},                 /* reload uninitialized slot */
    {slots,0x0c,8,0},                 /* alias private slots */
    {lexer,0x3c,9,10},                /* accept an extra character */
    {callee,0x06,1,2},                /* destination offset */
    {outer,0x00,0x53,0x55},           /* restore rbx from wrong push */
    {twice,0x0d,16,24},               /* misalign calls */
    {twice,0x20,8,0},                 /* clobber fourth call argument */
    {calls,0x24,1,2},                 /* lost call in loop */
    {held,0x22,0xd0,0xf0},            /* reuse caller-clobbered rsi */
};
static void reject(Fixture *f, size_t pos, Byte replacement) {
    Byte code[512];
    TvCert cert;
    CHECK(f->code.count<=sizeof code && pos<f->code.count);
    memcpy(code,f->code.bytes,f->code.count);
    code[pos]=replacement;
    TvCode mutated={code,f->code.count,f->code.base};
    const char *failure=tv_check(f->mir,mutated,&f->proof);
    if (!failure || strstr(failure,"unsupported") || !tv_prove(f->mir,mutated,&cert) || cert.size) {
        fprintf(stderr,"unexpected mutant result %s+%zx: %s\n", f->name,pos,failure?failure:"accepted");
        exit(1);
    }
}
static void mutation_tests(void) {
    for (size_t i=0;i<COUNT(mutants);++i) {
        Mutation m=mutants[i];
        Fixture *f=fixture(m.fn);
        if (m.pos>=f->code.count || f->start[m.pos]!=m.before) {
            fprintf(stderr,"compiler layout changed: %s+%zx\n",f->name,m.pos);
            exit(1);
        }
        reject(f,m.pos,m.after);
    }
    /* No benchmark function can silently lose mutation coverage. */
    for (size_t i=0;i<COUNT(corpus);++i) {
        size_t j=0;
        while (j<COUNT(mutants) && mutants[j].fn!=corpus[i].fn) ++j;
        CHECK(j<COUNT(mutants));
    }
    Fixture *f=fixture(outer);
    CHECK(f->start[4]==0xe8);
    reject(f,5,f->start[5]^1); /* changed relocated call target */
}
static void boundary_tests(void) {
    TvSlice s[]={{0x1000,48,0},{0x1010,8,0}};
    CHECK(tv_separate(0x2008,512,s,2));
    s[1].writable=1;
    CHECK(!tv_separate(0x2008,512,s,2));
    s[1].base=0x1030;
    CHECK(tv_separate(0x2008,512,s,2));
    CHECK(!tv_separate(0x2000,512,s,2));
    TvEntry entry={0x2008,16,s,2};
    Fixture *spill_fn=fixture(spill);
    CHECK(!tv_check_entry(spill_fn->mir,spill_fn->code,&spill_fn->proof,entry));
    entry.stack=8;
    CHECK(tv_check_entry(spill_fn->mir,spill_fn->code,&spill_fn->proof,entry));
    Fixture *caller=fixture(outer);
    CHECK(tv_check_entry(caller->mir,caller->code,&caller->proof,entry));
    entry.stack=16;
    CHECK(!tv_check_entry(caller->mir,caller->code,&caller->proof,entry));
    s[1].base=entry.rsp-8;
    CHECK(tv_check_entry(caller->mir,caller->code,&caller->proof,entry));
    const U bad[]={0x1e01,0x2000,0x2008,0x200f,UINT64_MAX-2};
    for (size_t i=0;i<COUNT(bad);++i) {
        s[1].base=bad[i];
        CHECK(!tv_separate(0x2008,512,s,2));
    }
    TvCert proof;
    const TvOp ret[]={R(0)};
    const Byte invalid[][8]={
        {0x48,0x89,0x3c,0x24,0x48,0x89,0xf8,0xc3}, /* store to return address */
        {0x48,0x89,0xfc,0x48,0x89,0xf8,0xc3},      /* overwrite stack pointer */
        {0x48,0x89,0xf8,0x53,0xc3},                /* unbalanced frame */
        {0x48,0x89,0xf8,0x5b,0xc3},                /* pop return address */
        {0x75,0x02,0x48,0x89,0xf8,0xc3},           /* unknown flags */
        {0xeb,0xfe}, {0xeb,0x7f}, {0x0f,0x0b},
    };
    for (size_t i=0;i<COUNT(invalid);++i)
        CHECK(tv_prove((TvMir){ret,1},(TvCode){invalid[i],8,0},&proof));
    Fixture *f=fixture(scaled);
    TvOp wrong[COUNT(mir_scaled)];
    memcpy(wrong,mir_scaled,sizeof wrong);
    wrong[1].c=22;
    TvMir bad_link={wrong,COUNT(wrong)};
    CHECK(tv_prove(bad_link,f->code,&proof) && tv_check(bad_link,f->code,&f->proof));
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
    printf("validations=%zu avg_prove_replay_us=%.6f\n",
           RUNS*COUNT(corpus), 1000.0*elapsed/(RUNS*COUNT(corpus)));
}

static void write_blob(FILE *out, const Byte *data, size_t len) {
    CHECK(len <= UINT16_MAX);
    CHECK(fputc((int)(len & 255),out)!=EOF && fputc((int)(len>>8),out)!=EOF);
    CHECK(fwrite(data,1,len,out)==len);
}

int main(int argc, char **argv) {
    CHECK(argc==2 || (argc==3 && !strcmp(argv[2],"--bench")));
    FILE *out = fopen(argv[1],"wb");
    CHECK(out && fwrite("TVC\1",1,4,out)==4);
    size_t total=0;
    for (size_t i=0;i<COUNT(corpus);++i) {
        Fixture *f=&corpus[i];
        f->code=(TvCode){f->start,(uintptr_t)f->stop-(uintptr_t)f->start,(uintptr_t)f->start};
        const char *err=tv_prove(f->mir,f->code,&f->proof);
        if (!err) err=tv_check(f->mir,f->code,&f->proof);
        if (err) { fprintf(stderr,"%s: %s\n",f->name,err); return 1; }
        write_blob(out,f->code.bytes,f->code.count);
        write_blob(out,f->proof.bytes,f->proof.size);
        differential(f);
        total+=f->proof.size;
    }
    CHECK(!fclose(out));
    mutation_tests();
    boundary_tests();
    printf("proven=%zu/%zu caught=%zu/%zu native_cases=%zu cert_bytes=%zu avg_cert_bytes=%.3f\n",
           COUNT(corpus),COUNT(corpus),COUNT(mutants)+1,COUNT(mutants)+1,
           COUNT(corpus)*TRIALS,total,(double)total/COUNT(corpus));
    if (argc==3) bench();
    return 0;
}
