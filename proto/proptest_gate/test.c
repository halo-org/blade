#define _POSIX_C_SOURCE 200809L
#include "specs.h"
#include <time.h>
#include "../../bench/ref_c/sha256.c"

#define COUNT(xs) (sizeof(xs)/sizeof((xs)[0]))
#define REQUIRE(cond) do { if (!(cond)) { fprintf(stderr,"%d: %s\n",__LINE__,#cond); exit(1); } } while (0)

enum { ORDER, BAG, INVOICE, ADD8, SHL8, SHA, ELF, SATURATE, SUBJECTS };
static Subject subjects[SUBJECTS]={
    [ORDER]={{1,1,1},PURE,{0}},
    [BAG]={{1,2,1},PURE,{0}},
    [INVOICE]={{2,1,1},PURE,{shipping,0,LIMIT,PRICE_LINES}},
    [ADD8]={{3,1,1},HARDWARE,{add_flags,2,LIMIT,RAW}},
    [SHL8]={{4,1,1},HARDWARE,{shift_flags,1,LIMIT,RAW}},
    [SHA]={{5,1,1},PURE,{0}},
    [ELF]={{6,1,1},BOOT,{0}},
    [SATURATE]={{7,1,1},PURE,{0}}
};

static void contracts(void) {
    FILE *f=fopen("../../grammar/examples/quicksort.blade","rb");
    char src[8192];
    REQUIRE(f);
    size_t n=fread(src,1,sizeof(src)-1,f);
    REQUIRE(feof(f) && !ferror(f) && !fclose(f));
    src[n]=0;
    REQUIRE(bind_sort(src,n,&subjects[ORDER].property,&subjects[BAG].property));
    char *old=strstr(src,"(old a)"), *bound=strstr(src,"1024");
    REQUIRE(old && bound);
    Property x,y;
    old[5]='b'; REQUIRE(!bind_sort(src,n,&x,&y)); old[5]='a';
    memcpy(bound,"13  ",4);
    REQUIRE(bind_sort(src,n,&x,&y) && x.max==13 && y.max==13);
    old[1]='x'; REQUIRE(!bind_sort(src,n,&x,&y));
    REQUIRE(!bind_sort(src,n/2,&x,&y));
}

static uint8_t sat(uint8_t x,uint8_t y) {
    uint8_t v=x+y;
    return v<x ? 255 : v;
}

static Binding finite_theorem(void) {
    // Exhaust the whole byte product, not a random sample of a larger type.
    uint8_t (*volatile implementation)(uint8_t,uint8_t)=sat;
    for (unsigned x=0; x<256; ++x) for (unsigned y=0; y<256; ++y)
        REQUIRE(implementation(x,y)==(x+y>255 ? 255 : x+y));
    return subjects[SATURATE].binding;
}

// NIST CSRC SHA256.pdf, one-block and two-block example messages.
static const char *messages[]={"abc","abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"};
static const char *answers[]={
    "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
    "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"
};

static void golden(unsigned i) {
    char hex[65];
    sha256(digest,(const uint8_t *)messages[i],strlen(messages[i]));
    for (unsigned j=0; j<8; ++j) snprintf(hex+8*j,9,"%08x",digest[j]);
    REQUIRE(!strcmp(hex,answers[i]));
}

static void bootstrap(const Decl *probe) {
    FILE *f=fopen("../../seed/hex0.hex","r");
    REQUIRE(f);
    char line[512]; uint8_t image[4096]; unsigned n=0;
    while (fgets(line,sizeof line,f)) {
        line[strcspn(line,"#;")]=0;
        int cursor=0, used; unsigned value;
        while (sscanf(line+cursor," %2x%n",&value,&used)==1) {
            REQUIRE(n<sizeof image);
            image[n++]=value; cursor+=used;
        }
    }
    REQUIRE(!ferror(f) && !fclose(f));
    REQUIRE(n>=120 && !memcmp(image,probe->literal,probe->length) && !memcmp(image,"\x7f" "ELF\2\1\1",7));
    REQUIRE(image[18]==62 && image[19]==0 && image[68]==5);
    uint64_t start, entry, length;
    memcpy(&entry,image+24,8); memcpy(&start,image+80,8); memcpy(&length,image+96,8);
    REQUIRE(length==n && entry>=start && entry-start<n);
}

// Pinned after discovery with seed 42. The gate receives these records only
// after independent replay against the old and repaired implementations.
static const Sample pinned[]={
    {2,{1,0}}, {2,{0,0}}, {2,{3,0xe1}}, {2,{0x7c,0x84}}, {1,{0x80}}
};
static unsigned before,after;
static Capture witness[5];

static void capture(unsigned i) {
    Property p=subjects[i].property;
    Capture *found=&witness[i], repeat;
    REQUIRE(campaign(p,42,4096,true,found)==FOUND && minimize(p,found));
    REQUIRE(campaign(p,42,4096,true,&repeat)==FOUND && minimize(p,&repeat));
    REQUIRE(found->trials==repeat.trials && found->attempts==repeat.attempts);
    REQUIRE(!memcmp(&found->original,&repeat.original,sizeof(Sample)));
    REQUIRE(!memcmp(&found->seed,&repeat.seed,sizeof(Sample)));
    REQUIRE(!memcmp(&found->seed,&pinned[i],sizeof(Sample)));
    REQUIRE(regression(p,found));
    REQUIRE(minimize(p,&repeat) && !memcmp(&found->seed,&repeat.seed,sizeof(Sample)));
    REQUIRE(found->seed.n<found->original.n);
    before+=1+found->original.n;
    after+=1+found->seed.n;
    printf("predicate=%u trials=%u original=%u seed=",i,found->trials,found->original.n);
    for (unsigned j=0; j<found->seed.n; ++j) printf("%02x",found->seed.data[j]);
    putchar('\n');
}

static Observation coverage_tie(const Sample *x,bool mutant) {
    if (!mutant) return (Observation){0};
    for (unsigned i=0; i<x->n; ++i)
        if (x->data[i]==128) return (Observation){3,1,1};
    if (x->n && x->data[0]==7) return (Observation){1,1,1};
    return (Observation){4,4,1}; // same assertion, different cause
}

static void guidance(void) {
    Property p={coverage_tie,0,2,PRICE_LINES};
    Capture c={.seed={2,{128,7}}};
    c.first=coverage_tie(&c.seed,true);
    REQUIRE(minimize(p,&c) && c.seed.n==1 && c.seed.data[0]==128);
    REQUIRE(regression(p,&c));
    p.max=LIMIT+1;
    REQUIRE(campaign(p,0,1,false,&c)==BAD_INPUT);
    REQUIRE(!minimize(p,&c));
}

static void suite(void) {
    const uint8_t add[]={255,1}, shift[]={128}, hdr[]={0x7f,'E','L','F'};
    Decl good[15]={0};
    for (unsigned i=0; i<5; ++i) {
        capture(i);
        Binding key=subjects[i].binding;
        good[i]=(Decl){key,GENERATED,0,4096,NULL,0};
        good[5+i]=(Decl){key,COUNTEREXAMPLE,1+i,0,witness[i].seed.data,witness[i].seed.n};
    }
    for (unsigned i=0; i<2; ++i)
        good[10+i]=(Decl){subjects[SHA].binding,GOLDEN,6+i,0,(const uint8_t *)messages[i],strlen(messages[i])};
    good[12]=(Decl){subjects[ADD8].binding,BOUNDARY,8,0,add,sizeof add};
    good[13]=(Decl){subjects[SHL8].binding,BOUNDARY,9,0,shift,sizeof shift};
    good[14]=(Decl){subjects[ELF].binding,BOUNDARY,10,0,hdr,sizeof hdr};
    Decl receipts[10];
    for (unsigned i=0; i<5; ++i)
        receipts[i]=(Decl){subjects[i].binding,COUNTEREXAMPLE,1+i,0,pinned[i].data,pinned[i].n};
    memcpy(receipts+5,good+10,5*sizeof(Decl));
    Binding theorem=finite_theorem();
    Inventory db={subjects,COUNT(subjects),&theorem,1,receipts,COUNT(receipts)};
    unsigned accepted=0, rejected=0;
    for (unsigned i=0; i<COUNT(good); ++i) {
        REQUIRE(gate(db,good[i],good,i)==ACCEPT);
        ++accepted;
        if (i<5) {
            Capture run_info;
            REQUIRE(campaign(subjects[i].property,42,good[i].trials,false,&run_info)==PASS);
            REQUIRE(run_info.trials==good[i].trials && run_info.retained && run_info.coverage);
        } else if (i<10) REQUIRE(regression(subjects[i-5].property,&witness[i-5]));
        else if (i<12) golden(i-10);
        else if (i<14) {
            Sample row={.n=good[i].length};
            memcpy(row.data,good[i].literal,row.n);
            REQUIRE(!subjects[i-9].property.holds(&row,false).fault);
        } else bootstrap(&good[i]);
    }
    Decl bad[15];
    memcpy(bad,good,sizeof bad);
    bad[0]=(Decl){theorem,EXAMPLE,0,0,add,sizeof add};
    bad[1]=(Decl){theorem,EXAMPLE,0,0,shift,sizeof shift};
    bad[2]=(Decl){subjects[INVOICE].binding,EXAMPLE,0,0,shift,sizeof shift};
    bad[3].trials=1;
    bad[4].literal=shift; bad[4].length=1;
    bad[5].binding.predicate=2; // right function, wrong postcondition
    bad[6].source=0;
    bad[7].binding.revision++;
    bad[8].literal=shift; bad[8].length=1;
    bad[9].role=GOLDEN;
    bad[10].source=7; // other NIST vector
    bad[11].literal=add; bad[11].length=2;
    bad[12].binding=subjects[ORDER].binding;
    bad[13].role=GENERATED;
    // bad[14] is a duplicate of an accepted boot probe.
    const enum Verdict expected[]={REDUNDANT,REDUNDANT,UNTAGGED,BAD_GENERATOR,BAD_GENERATOR,
        BAD_SOURCE,BAD_SOURCE,BAD_SOURCE,BAD_SOURCE,BAD_SOURCE,BAD_SOURCE,BAD_SOURCE,
        BAD_SOURCE,BAD_GENERATOR,DUPLICATE};
    for (unsigned i=0; i<COUNT(bad); ++i) {
        enum Verdict reason=gate(db,bad[i],good,COUNT(good));
        REQUIRE(reason==expected[i]);
        rejected+=reason!=ACCEPT;
    }
    printf("suites=%zu junk_tests_flagged_pct=%.1f signal_tests_accepted_pct=%.1f\n",
           COUNT(good),100.0*rejected/COUNT(bad),100.0*accepted/COUNT(good));
    printf("original_bytes=%u minimized_bytes=%u shrink_ratio=%.6f\n",before,after,(double)before/after);
}

static uint64_t nanos(void) {
    struct timespec t;
    REQUIRE(!clock_gettime(CLOCK_MONOTONIC,&t));
    return (uint64_t)t.tv_sec*1000000000+t.tv_nsec;
}
static void benchmark(void) {
    uint64_t times[7];
    enum { TRIALS=50000 };
    for (unsigned r=0; r<COUNT(times); ++r) {
        uint64_t start=nanos();
        for (unsigned j=0; j<5; ++j) {
            Capture run_info;
            REQUIRE(campaign(subjects[j].property,42,TRIALS,false,&run_info)==PASS);
            REQUIRE(run_info.trials==TRIALS && run_info.coverage);
        }
        uint64_t elapsed=nanos()-start;
        unsigned pos=r;
        while (pos && times[pos-1]>elapsed) { times[pos]=times[pos-1]; --pos; }
        times[pos]=elapsed;
    }
    printf("props_per_sec=%.0f trials=%u median_ns=%llu\n",1e9*5*TRIALS/times[3],
           5*TRIALS,(unsigned long long)times[3]);
}
int main(int argc,char **argv) {
    contracts();
    guidance();
    suite();
    if (argc==2 && !strcmp(argv[1],"bench")) benchmark();
}
