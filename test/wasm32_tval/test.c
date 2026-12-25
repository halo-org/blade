#define _POSIX_C_SOURCE 200809L
#include "examples.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>
#define MUST(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); exit(1); } } while (0)

static Module decoded;
static Mir mir;
static Layout layout;
static Binary wasm;
static Proof cert;
static size_t cert_len;
static unsigned mutants, corrupt, prefixes, unsafe;

static void load(unsigned i) {
    example(i,&mir,&layout);
    compile(&mir,&layout,&wasm);
    cert_len=derive(&mir,wasm.data,wasm.n,&cert);
    MUST(cert_len && check(&mir,wasm.data,wasm.n,&cert,cert_len));
}
static void change(size_t offset, unsigned replacement, bool well_typed) {
    MUST(offset<wasm.n && replacement!=wasm.data[offset]);
    uint8_t saved=wasm.data[offset];
    wasm.data[offset]=replacement;
    MUST(decode(&decoded,wasm.data,wasm.n)==well_typed);
    MUST(!check(&mir,wasm.data,wasm.n,&cert,cert_len));
    Proof fresh;
    size_t len=derive(&mir,wasm.data,wasm.n,&fresh);
    MUST(!len || !check(&mir,wasm.data,wasm.n,&fresh,len));
    wasm.data[offset]=saved;
    ++mutants;
}
static void mutations(void) {
    load(0);
    change(wasm.term[1]+1,0,true); /* branch to loop instead of exit */
    change(wasm.term[2]+1,4,false);
    change(wasm.row[3],ADD,true); /* increment instead of decrement */
    load(1);
    change(wasm.row[1],GES,true);
    change(wasm.term[2]+1,1,true);
    load(2);
    change(wasm.row[1],0x77,true); /* rotl */
    load(3);
    change(wasm.row[3]+2,1,true); /* one byte past the end at maximal base */
    change(wasm.row[3],LOAD32,true);
    load(4);
    change(wasm.row[2]+1,177,true); /* i32x4.sub */
    change(wasm.row[3]+3,1,true);
    load(5);
    change(wasm.row[1],DIVU,true);
    load(6);
    change(wasm.row[0]-1,0,true); /* x/x permits division by zero */
    change(wasm.row[0]-1,127,false); /* invalid local */
    change(wasm.row[0],DIVS,false); /* i64 arguments to i32.div_s */
    load(7);
    change(wasm.row[0],DIVS,true);
    load(8);
    change(wasm.row[0],DIVS64,true);
    load(9);
    change(wasm.row[2]-1,2,true); /* store the old value */
    change(wasm.row[3]+2,1,true);
    load(10);
    change(wasm.row[1],LTU,true); /* invert guard */
    size_t cond=wasm.term[0]-2;
    MUST(wasm.data[cond]==GET);
    wasm.data[cond]=CONST;
    change(cond+1,0,true); /* remove the bounds guard: br_if is never taken */
    wasm.data[cond]=GET;
    change(wasm.term[1],UNREACH,true);
    load(11);
    change(wasm.row[0]+1,31,true);
}

/* Keep MIR and bytes in agreement. These must fail the trap proof itself,
   not just the comparison of instruction names or immediates. */
static void expect_unsafe(void) {
    compile(&mir,&layout,&wasm);
    MUST(decode(&decoded,wasm.data,wasm.n));
    size_t len=derive(&mir,wasm.data,wasm.n,&cert);
    MUST(len && !safe(&mir,PAGE) && !check(&mir,wasm.data,wasm.n,&cert,len));
    ++unsafe;
}
static void traps(void) {
    load(3); mir.row[3].imm=1; expect_unsafe();
    load(9); mir.row[2].imm=1; expect_unsafe(); /* straddling scalar store */
    load(4); mir.row[0].imm=1; expect_unsafe(); /* straddling SIMD load */
    load(4); mir.row[3].imm=UINT32_MAX; expect_unsafe();
    load(5); mir.pre[0].hi=UINT32_MAX;
    for (unsigned b=0; b<mir.nb; ++b) mir.block[b].inv[0].hi=UINT32_MAX;
    expect_unsafe();
    load(6); mir.pre[1].hi=mir.block[0].inv[1].hi=UINT64_MAX; expect_unsafe();
    load(7); mir.pre[1].lo=mir.block[0].inv[1].lo=0; expect_unsafe();
    load(8); mir.pre[1].lo=mir.block[0].inv[1].lo=0; expect_unsafe();
    load(10); mir.row[0].imm=PAGE-2; expect_unsafe();
    load(10); mir.row[1].op=GES; expect_unsafe(); /* signed test cannot prove upper bound */
    load(3); mir.row[5].imm=2; expect_unsafe(); /* bad backedge invariant */
}
static uint64_t ns(void) {
    struct timespec t;
    MUST(!clock_gettime(CLOCK_MONOTONIC,&t));
    return (uint64_t)t.tv_sec*1000000000+t.tv_nsec;
}
static void save(const char *name, const char *ext, const void *data, size_t len) {
    char path[128];
    snprintf(path,sizeof(path),"%s.%s",name,ext);
    FILE *out=fopen(path,"wb");
    MUST(out && fwrite(data,1,len,out)==len && !fclose(out));
}
int main(int argc, char **argv) {
    MUST(argc==1 || (argc==2 && !strcmp(argv[1],"--bench")));
    enum { REPS=2000 };
    uint64_t total=0;
    size_t proof_bytes=0;
    for (unsigned id=0; id<EXAMPLES; ++id) {
        const char *name=example(id,&mir,&layout);
        load(id);
        save(name,"wasm",wasm.data,wasm.n);
        uint8_t wire[2*(BLOCKS+ROWS)];
        MUST(!(cert_len%2) && cert_len<=sizeof(wire));
        for (size_t j=0; j<cert_len/2; ++j) {
            wire[2*j]=(uint8_t)cert.pc[j];
            wire[2*j+1]=(uint8_t)(cert.pc[j]>>8);
        }
        save(name,"proof",wire,cert_len);
        proof_bytes+=cert_len;
        for (size_t i=0; i<cert_len/2; ++i) {
            Proof bad=cert;
            bad.pc[i]=UINT16_MAX;
            MUST(!check(&mir,wasm.data,wasm.n,&bad,cert_len));
            ++corrupt;
        }
        for (size_t n=0; n<cert_len; ++n) {
            MUST(!check(&mir,wasm.data,wasm.n,&cert,n));
            ++corrupt;
        }
        MUST(!check(&mir,wasm.data,wasm.n,&cert,cert_len+1));
        ++corrupt;
        for (size_t n=0; n<wasm.n; ++n) {
            MUST(!check(&mir,wasm.data,n,&cert,cert_len));
            ++prefixes;
        }
        if (argc==1) continue;
        uint64_t start=ns();
        for (unsigned j=0; j<REPS; ++j) {
            size_t len=derive(&mir,wasm.data,wasm.n,&cert);
            MUST(len && check(&mir,wasm.data,wasm.n,&cert,len));
        }
        total+=ns()-start;
    }
    mutations(); traps();
    printf("valid=%d mutants_rejected=%u unsafe_pairs=%u bad_certs=%u prefixes=%u total_proof_bytes=%zu\n",
           EXAMPLES,mutants,unsafe,corrupt,prefixes,proof_bytes);
    if (argc==2) printf("avg_validate_us=%.4f (%u derive+replay pairs)\n",total/(1000.*REPS*EXAMPLES),REPS*EXAMPLES);
    return 0;
}
