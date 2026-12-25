#define _POSIX_C_SOURCE 200809L
#include "canon.h"
#include <stdlib.h>
#include <time.h>

#define MUST(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); exit(1); } } while (0)
#define LEN(a) (sizeof(a)/sizeof((a)[0]))
#define BOUNDS " (uses) (bounds (stack 16) (heap 0) (steps 512)) "
#define FN(name,args,ret,body) "(fn " name " (params " args ") " ret BOUNDS "(body " body "))"
#define MOD(code) "(module Test (export f) (import) " code ")"
#define F(args,ret,body) MOD(FN("f",args,ret,body))
#define COLOR "(enum Color u8 (Red 0) (Green 1))"
#define CASE(arms) MOD(COLOR FN("f","(x Color)","u8","(return (match x " arms "))"))
#define G FN("g","(a u8)","u8","(return a)")
#define PRINT "(axiom Console.put (sig u8 unit))"

static const struct { enum Issue want; const char *source; } cases[]={
    {UNUSED,F("(x u8)","u8","(return 0)")},
    {UNUSED,F("","u8","(let x 2) (return 1)")},
    {UNUSED,F("","u8","(var v u8 0) (set! v 1) (return 0)")},
    {UNUSED_IMPORT,"(module M (export f) (import Console) " PRINT FN("f","","unit","(return unit)") ")"},
    {UNUSED_IMPORT,"(module M (export f) (import Unused) " FN("f","","unit","(return unit)") ")"},
    {SHADOW,F("(x u8)","u8","(let x x) (return x)")},
    {SHADOW,F("(x bool)","bool","(when x (body (let x false) (return x))) (return x)")},
    {SHADOW,F("(x u8)(x u8)","u8","(return x)")},
    {SHADOW,MOD(COLOR COLOR FN("f","","u8","(return 1)"))},
    {DEAD,F("","u8","(return 1) (return 2)")},
    {DEAD,F("(b bool)","u8","(if b (body (return 1)) (body (return 2))) (return 3)")},
    {DEAD,F("","unit","(when false (body (return unit))) (return unit)")},
    {DEAD,MOD(G FN("f","","u8","(return 1)"))},
    {DEAD,MOD(FN("g","","u8","(return (g))") FN("f","","u8","(return 0)"))},
    {CONVERSION,F("(x u32)","u8","(return x)")},
    {CONVERSION,F("(x u8)","i8","(return x)")},
    {CONVERSION,F("(a i32)(b u32)","bool","(return (== a b))")},
    {CONVERSION,F("","u8","(return 256)")},
    {CONVERSION,F("","i64","(return 0x8000000000000000)")},
    {CONVERSION,F("","u64","(return 18446744073709551616)")},
    {CONVERSION,F("(x i16)","u16","(var a u16 1) (set! a x) (return a)")},
    {CONVERSION,MOD(G FN("f","(x u16)","u8","(return (g x))"))},
    {IGNORED,MOD(G FN("f","","unit","(call g 1) (return unit)"))},
    {IGNORED,"(module M (export f) (import IO) (axiom IO.read (sig u8)) "
             FN("f","","unit","(call IO.read) (return unit)") ")"},
    {PRECEDENCE,F("","u8","(return 1 + 2 * 3)")},
    {PRECEDENCE,F("","u8","(return (+ 1 2 3))")},
    {EXHAUSTIVE,CASE("(Red 1)")},
    {EXHAUSTIVE,CASE("(Red 1)(Red 2)")},
    {EXHAUSTIVE,CASE("(Blue 1)(Red 2)")},
    {CONVERSION,CASE("(Red 1)(Green false)")},
    {PROSE,F("","u8","; stale explanation\n(return 0)")},
    {PROSE,F("","u8","/* ignored */ (return 0)")},
    {PROSE,MOD("(meta docs \"stale\")" FN("f","","u8","(return 0)"))},
    {OK,CASE("(Green 255)(Red 0)")},
    {OK,F("","u64","(return 0xffffffffffffffff)")},
    {OK,F("(x i8)","i8","(return (+ x 127))")},
    {OK,F("(x u8)","u8","(var y u8 0)(set! y x)(return y)")},
    {OK,F("(x bool)","u8","(if x (body (let z true)(assert z)(return 2)) (body (return 3)))")},
    {OK,MOD(FN("f","(b u8)","u8","(return (g b))") G)},
    {OK,"(module Test (export f) (import Console) " PRINT FN("f","(x u8)","unit","(call Console.put x)(return unit)") ")"},
};

static Tree tree;
static Output formatted, again;
static unsigned roundtrips;
static void layout(const char *src, size_t len, Output *out) {
    MUST(parse(&tree,src,len));
    MUST(canonical(&tree,out));
    /* Machine-check the one-visit and bounded expansion invariants. */
    MUST(out->visits==tree.count && out->scanned<=len);
    MUST(out->size<=len+65*tree.count+1);
}
static void roundtrip(const char *src, size_t n) {
    layout(src,n,&formatted);
    layout(formatted.text,formatted.size,&again);
    MUST(again.size==formatted.size && !memcmp(again.text,formatted.text,again.size));
    ++roundtrips;
}
static void directed(void) {
    for (unsigned i=0; i<LEN(cases); ++i) {
        const char *src=cases[i].source;
        enum Issue want=cases[i].want;
        if (want==PRECEDENCE || (want==PROSE && !strstr(src,"(meta"))) {
            MUST(!parse(&tree,src,strlen(src)));
            continue;
        }
        roundtrip(src,strlen(src));
        enum Issue got=verify(&tree);
        if (got!=want) {
            fprintf(stderr,"case %u wanted %s got %s: %s\n",i,rules[want],rules[got],src);
            exit(1);
        }
    }
}
static void stress(void) {
    static char buf[200000];
    for (unsigned depth=1; depth<=250; ++depth) {
        int n=sprintf(buf,"(module M(export f)(import)(fn f(params(x bool))bool" BOUNDS "(body(return ");
        for (unsigned j=0; j<depth; ++j) n+=sprintf(buf+n,"(not ");
        buf[n++]='x';
        memset(buf+n,')',depth+4);
        roundtrip(buf,n+depth+4);
        MUST(verify(&tree)==OK);
    }
    int n=sprintf(buf,"(module M(export f)(import)(fn f(params ");
    for (unsigned j=0; j<400; ++j) n+=sprintf(buf+n,"(p%u bool)",j);
    n+=sprintf(buf+n,") unit" BOUNDS "(body");
    for (unsigned j=0; j<400; ++j) n+=sprintf(buf+n,"(assert p%u)",j);
    n+=sprintf(buf+n,"(return unit))))");
    roundtrip(buf,n);
    MUST(verify(&tree)==OK);
    n=sprintf(buf,"(module M(export f)(import");
    for (unsigned j=4096; j--;) n+=sprintf(buf+n," same_prefix_%04u",j);
    n+=sprintf(buf+n,")" FN("f","","unit","(return unit)") ")");
    roundtrip(buf,n);
    unsigned start=tree.nodes[2].end+1;
    for (unsigned j=0; j<4096; ++j) {
        char name[32];
        sprintf(name,"same_prefix_%04u",j);
        const Node *token=tree.nodes+start+j;
        MUST(token->len==strlen(name) && !memcmp(tree.src+token->pos,name,token->len));
    }
    /* An identifier may be far deeper than the grammar nesting bound. */
    n=sprintf(buf,"(module M(export f)(import ");
    for (unsigned j=0; j<2; ++j) {
        memset(buf+n,'a',65536);
        n+=65536;
        buf[n++]=(char)('z'-j);
        buf[n++]=' ';
    }
    n+=sprintf(buf+n,")" FN("f","","unit","(return unit)") ")");
    roundtrip(buf,n);
    const char *duplicate="(module M(export f f)(import)" FN("f","","unit","(return unit)") ")";
    MUST(parse(&tree,duplicate,strlen(duplicate)) && !canonical(&tree,&formatted));
}

static uint64_t ns(void) {
    struct timespec ts;
    MUST(!clock_gettime(CLOCK_MONOTONIC,&ts));
    return (uint64_t)ts.tv_sec*1000000000+ts.tv_nsec;
}
int main(int argc, char **argv) {
    directed(); stress();
    static char inputs[32][65536];
    size_t sizes[32], bytes=0;
    bool bench=argc>1 && !strcmp(argv[1],"--bench");
    int first=1+bench, count=argc-first;
    MUST(count>0 && count<=32);
    for (int i=0; i<count; ++i) {
        FILE *f=fopen(argv[first+i],"rb");
        MUST(f);
        sizes[i]=fread(inputs[i],1,sizeof inputs[i],f);
        MUST(feof(f) && !ferror(f) && !fclose(f));
        bytes+=sizes[i];
        roundtrip(inputs[i],sizes[i]);
    }
    printf("lint_classes_eliminated=%u cases=%zu roundtrips=%u idempotency_pass=1\n",
           CLASS_COUNT-1,LEN(cases),roundtrips);
    if (bench) {
        uint64_t times[9];
        enum { RUNS=100 };
        for (unsigned j=0; j<LEN(times); ++j) {
            uint64_t start=ns();
            for (unsigned k=0; k<RUNS; ++k)
                for (int i=0; i<count; ++i) layout(inputs[i],sizes[i],&formatted);
            uint64_t elapsed=ns()-start;
            unsigned k=j;
            while (k && elapsed<times[k-1]) { times[k]=times[k-1]; --k; }
            times[k]=elapsed;
        }
        printf("corpus_bytes=%zu fmt_mb_s=%.3f\n",bytes,bytes*1000.*RUNS/times[4]);
    }
    free(tree.nodes); free(formatted.text); free(again.text);
}
