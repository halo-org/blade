#define _POSIX_C_SOURCE 200809L
#include "hard.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { SAMPLES=11 };
static Goal g;
static Proof p;

static uint64_t now(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC,&t)) abort();
    return (uint64_t)t.tv_sec*1000000000 + t.tv_nsec;
}
static int compare(const void *a, const void *b) {
    uint64_t x=*(const uint64_t *)a, y=*(const uint64_t *)b;
    return (x>y)-(x<y);
}

// One warm-up per obligation, then time construction-independent search
// and complete local replay. The standalone checker consumes the stream.
static void bench(FILE *out) {
    uint64_t medians[TOTAL];
    int valid=0, refuted=0;
    for (int i=0; i<TOTAL; ++i) {
        build(&g,i);
        uint64_t times[SAMPLES];
        int expected=i<VALID ? UNSAT : SAT;
        for (int j=-1; j<SAMPLES; ++j) {
            uint64_t begin=now();
            int verdict=prove(&g,&p);
            bool pass=verify(&g,&p);
            uint64_t elapsed=now()-begin;
            if (!pass || verdict!=expected) {
                fprintf(stderr,"failed %d %s: verdict %d replay %d\n",i,label(i),verdict,pass);
                exit(1);
            }
            if (j>=0) times[j]=elapsed;
        }
        if (expected==UNSAT) ++valid; else ++refuted;
        qsort(times,SAMPLES,sizeof *times,compare);
        medians[i]=times[SAMPLES/2];
        if (!transfer(out,&g,&p,true)) exit(1);
    }
    qsort(medians,TOTAL,sizeof *medians,compare);
    printf("hard_valid_discharged_pct=%.2f hard_mutants_refuted_pct=%.2f\n",
           valid*100.0/VALID,refuted*100.0/MUTANTS);
    printf("median_ms=%.6f p99_ms=%.6f\n",medians[TOTAL/2]/1e6,
           medians[(99*TOTAL+99)/100-1]/1e6);
}

// Reduced-domain oracle for the general mask-delta rule, including masks
// with overlapping set/clear requests and unconstrained changed bits.
static unsigned random8(void) {
    static uint32_t state=345;
    state=state*1664525u+1013904223u;
    return state>>24;
}
static void exhaustive(void) {
    g.tag=COUNT;
    g.pop.n=1;
    for (int i=0; i<2048; ++i) {
        unsigned vacant=random8(), occupied=random8() & ~vacant;
        unsigned set=random8(), clear=random8();
        if (i%2) { set&=vacant; clear&=occupied; }
        int delta=i%2 ? __builtin_popcount(set)-__builtin_popcount(clear) : (int)(random8()%17)-8;
        g.pop.cases[0]=(Effect){vacant,occupied,set,clear,delta};
        int expected=UNSAT;
        for (unsigned x=0; x<256; ++x) {
            if ((x&vacant) || (x&occupied)!=occupied) continue;
            unsigned y=(x|set)&~clear;
            if (__builtin_popcount(y)-__builtin_popcount(x)!=delta) expected=SAT;
        }
        assert(prove(&g,&p)==expected && verify(&g,&p));
    }
}

// Check that a proof is not merely exploiting inconsistent preconditions.
// The trusted builders put the negated goal last, after all hypotheses.
static void consistent(void) {
    static VC v;
    for (int i=0; i<VALID; ++i) {
        build(&g,i);
        if (g.tag==COUNT) {
            for (unsigned j=0; j<g.pop.n; ++j) {
                Effect e=g.pop.cases[j];
                assert(!(e.vacant & e.occupied));
            }
            continue;
        }
        if (g.tag==QUANTIFIED) {
            Plan plan={0};
            for (int j=0; j<g.quant.nr; ++j) plan.instances[j]=domain(g.quant.rule[j]);
            for (int j=0; j<g.quant.width; ++j) plan.image[j]=j;
            assert(ground(&g.quant,&plan,&v));
        } else v=g.vc;
        assert(v.nh>0);
        --v.nh;
        solve(&v,&p.cert.conclusion);
        assert(p.cert.conclusion.verdict==SAT && check(&v,&p.cert.conclusion));
    }
}

static void affine_tests(void) {
    // Distribute a stride over an overflowing sum modulo 2^64.
    g.tag=GROUND;
    VC *v=&g.vc;
    init(v);
    BV b={64,9,{{0,UINT64_MAX},{0,UINT64_MAX}},
        {{X,0,0,0},{Y,0,0,0},{LITERAL,0,0,56},{ADD,0,1,0},{MUL,3,2,0},
         {MUL,0,2,0},{MUL,1,2,0},{ADD,5,6,0},{EQ,4,7,0}}};
    Word x=bits(v,64), y=bits(v,64);
    assume(v,-predicate(v,b,x,y));
    assert(prove(&g,&p)==UNSAT && p.affine && verify(&g,&p));
    // x*x=x agrees at every sampled basis point. An affine certificate
    // must not be accepted for the nonlinear formula, even on those values.
    v->bv[0].formula=(BV){64,3,{{0,UINT64_MAX},{0,0}},
        {{X,0,0,0},{MUL,0,0,0},{EQ,1,0,0}}};
    for (int j=0; j<3; ++j) p.coeff[1][j]=p.coeff[0][j];
    assert(!verify(&g,&p));
    assert(prove(&g,&p)==SAT && !p.affine && verify(&g,&p));
}

static void tamper(void) {
    for (int i=0; i<TOTAL; ++i) {
        build(&g,i);
        int verdict=prove(&g,&p);
        assert(verdict!=UNKNOWN && verify(&g,&p));
        Result *r=&p.cert.conclusion;
        if (p.affine) p.coeff[0][0]^=1;
        else if (g.tag==COUNT) {
            if (verdict==SAT) p.count.selector=g.pop.n;
            else p.count.contribution[0][0]^=1;
        } else if (verdict==SAT) {
            // Force the mutated goal to hold instead of refuting it. For
            // bit circuits, replace a Boolean primary input with a nonbit.
            if (g.tag==QUANTIFIED) {
                memset(r->model.z,0,sizeof r->model.z);
                Forall q=g.quant.goal;
                for (int j=q.hi-1; j>=q.lo; --j)
                    r->model.z[read_id(&g.quant,q.left,j)]=
                        r->model.z[read_id(&g.quant,q.right,j)]+q.delta;
            } else r->model.bit[2]=2;
        } else if (g.tag==QUANTIFIED && p.cert.plan.induction) {
            p.cert.step.trace[0]=0;
        } else if (g.tag==QUANTIFIED && g.quant.bag) {
            p.cert.plan.image[0]=p.cert.plan.image[1];
        } else if (g.tag==GROUND && g.vc.nb) {
            r->lemmas[0].kind=NO_LEMMA;
        } else r->trace[0]=0;
        if (verify(&g,&p)) {
            fprintf(stderr,"accepted corrupted evidence: %d %s\n",i,label(i));
            exit(1);
        }
    }
    exhaustive();
    consistent();
    affine_tests();
    puts("PASS: 75 tamper rejections, 2048 exhaustive bitmap cases, 50 consistent premises, affine checks");
}

int main(int argc, char **argv) {
    if (argc!=2) return 2;
    if (!strcmp(argv[1],"--tamper")) { tamper(); return 0; }
    FILE *out=fopen(argv[1],"wb");
    if (!out) return 1;
    bench(out);
    return fclose(out)!=0;
}
