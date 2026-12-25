#define _POSIX_C_SOURCE 200809L
#include "cases.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define COUNT(a) (sizeof(a)/sizeof(*(a)))
#define CHECK(e) do { if (!(e)) { fprintf(stderr,"line %d: %s\n",__LINE__,#e); exit(1); } } while (0)
_Static_assert(COUNT(good)==45 && COUNT(bad)==15,"corpus size");

static const Case *example(unsigned i) {
    return i<COUNT(good) ? &good[i] : &bad[i-COUNT(good)];
}

static void corpus(void) {
    unsigned kinds[5]={0}, rules[NO_OVERFLOW+1]={0};
    for (unsigned i=0; i<60; ++i) {
        const Case *c=example(i);
        const VC *v=&c->vc;
        Cert p;
        solve(v,&p);
        if (!check(v,&p) || (p.kind==COUNTEREXAMPLE)!=(i>=45)) {
            fprintf(stderr,"%s: incorrect result kind=%u\n",c->name,p.kind);
            exit(1);
        }
        ++kinds[p.kind];
        if (p.kind==REWRITE) ++rules[p.rule];
        if (p.kind==COUNTEREXAMPLE) {
            printf("%-28s x=0x%016" PRIx64 " y=0x%016" PRIx64 "\n",c->name,p.witness[0],p.witness[1]);
            for (unsigned r=0; r<=NO_OVERFLOW; ++r) {
                Cert q={.kind=REWRITE,.rule=r};
                CHECK(!check(v,&q));
            }
        } else {
            /* Alter evidence while keeping the original VC fixed. */
            Cert q=p;
            if (q.kind==BOUNDS) q.facts[0].one=q.facts[0].zero=1;
            if (q.kind==REWRITE) q.rule=NO_OVERFLOW+1;
            if (q.kind==BLAST) q.plan.active[0]^=1;
            CHECK(!check(v,&q));
        }
    }
    for (unsigned i=0; i<=NO_OVERFLOW; ++i) CHECK(rules[i]);
    CHECK(kinds[BOUNDS] && kinds[BLAST]);
    printf("bounds=%u rewrite=%u blast=%u counterexamples=%u verified=60/60\n",
           kinds[BOUNDS],kinds[REWRITE],kinds[BLAST],kinds[COUNTEREXAMPLE]);
}

static void negative(void) {
    VC v=good[0].vc;
    Cert p;
    solve(&v,&p);
    CHECK(p.kind==BOUNDS);
    v.code[1].imm=8; /* a well-formed but now false statement */
    CHECK(!check(&v,&p));
    p.facts[1].lo=p.facts[1].hi=8;
    CHECK(!check(&v,&p));
    v=good[0].vc; v.w=0; CHECK(!check(&v,&p));
    v=good[0].vc; v.n=CAP+1; CHECK(!check(&v,&p));
    v=good[0].vc; v.code[2].a=2; CHECK(!check(&v,&p));
    v=good[0].vc; v.code[2]=(Expr)I(DIV,0,0); CHECK(!check(&v,&p));
    v=good[0].vc; v.code[2]=(Expr)I(SHL,0,64); CHECK(!check(&v,&p));
    v=good[35].vc; solve(&v,&p); CHECK(p.kind==BLAST);
    p.plan.bits[0]=MAX_BITS+1; CHECK(!check(&v,&p));
    p.plan.bits[0]=0; CHECK(!check(&v,&p));
    v=bad[13].vc; solve(&v,&p); CHECK(p.kind==COUNTEREXAMPLE && p.witness[0]==73);
    p.witness[0]++; CHECK(!check(&v,&p));
    p.witness[0]=256; CHECK(!check(&v,&p));
    /* Absence of a failing boundary sample is not a proof. */
    v.domain[0]=(Range)U32; solve(&v,&p); CHECK(p.kind==UNKNOWN && !check(&v,&p));
}

static uint64_t random_word(void) {
    static uint64_t x=UINT64_C(0x74129ae21d);
    x^=x<<13; x^=x>>7; x^=x<<17;
    return x;
}

/* Force the bit circuit on singleton inputs. Compare against native
 * unsigned C arithmetic via a claimed equality and a one-bit mutation. */
static void differential(void) {
    unsigned total=0, blast=0;
    for (unsigned w=32; w<=64; w*=2) {
        uint64_t m=W>>(64-w);
        for (unsigned i=0; i<128; ++i) {
            uint64_t x=random_word()&m, y=random_word()&m, k=i%w, d=y|1;
            VC v={w,6,{R(x,x),R(y,y)},{X0,Y1,I(ROL,0,0),B(ADD,2,1),K(0),B(EQ,3,4)}};
            for (unsigned op=SHL; op<=ULE; ++op) {
                uint64_t z=0;
                v.code[3]=(Expr){op,2,1,op==DIV ? d : k};
                switch (op) {
                case SHL: z=x<<k; break;
                case SHR: z=x>>k; break;
                case ROL: z=(x<<k)|(x>>((w-k)%w)); break;
                case ROR: z=(x>>k)|(x<<((w-k)%w)); break;
                case DIV: z=x/d; break;
                case ADD: z=x+y; break;
                case SUB: z=x-y; break;
                case MUL: z=x*y; break;
                case AND: z=x&y; break;
                case OR: z=x|y; break;
                case XOR: z=x^y; break;
                case CARRY: z=x>m-y; break;
                case EQ: z=x==y; break;
                case ULT: z=x<y; break;
                case ULE: z=x<=y; break;
                }
                for (unsigned flip=0; flip<=1; ++flip) {
                    Cert p;
                    v.code[4].imm=(z&m)^flip;
                    solve(&v,&p);
                    CHECK(check(&v,&p) && (p.kind==COUNTEREXAMPLE)==flip);
                    blast+=p.kind==BLAST;
                    ++total;
                }
            }
        }
    }
    printf("differential=%u including %u exact blast proofs\n",total,blast);
}

static uint64_t ns(void) {
    struct timespec t;
    CHECK(clock_gettime(CLOCK_MONOTONIC,&t)==0);
    return (uint64_t)t.tv_sec*1000000000+t.tv_nsec;
}

static int compare(const void *x, const void *y) {
    uint64_t a=*(const uint64_t*)x,b=*(const uint64_t*)y;
    return (a>b)-(a<b);
}

static void bench(void) {
    enum { REPEATS=128 };
    uint64_t solve_time[60], combined[60];
    for (unsigned i=0; i<60; ++i) {
        const VC *v=&example(i)->vc;
        Cert p;
        uint64_t start=ns();
        for (unsigned j=0; j<REPEATS; ++j) solve(v,&p);
        solve_time[i]=ns()-start;
        start=ns();
        for (unsigned j=0; j<REPEATS; ++j) {
            solve(v,&p);
            CHECK(check(v,&p));
        }
        combined[i]=ns()-start;
    }
    qsort(solve_time,60,sizeof(uint64_t),compare);
    qsort(combined,60,sizeof(uint64_t),compare);
    printf("repeats=%d median_vc_us=%.6f median_solve_check_us=%.6f max_solve_check_us=%.6f\n",
           REPEATS,(solve_time[29]+solve_time[30])/(2000.*REPEATS),
           (combined[29]+combined[30])/(2000.*REPEATS),combined[59]/(1000.*REPEATS));
}

int main(int argc, char **argv) {
    (void)argv;
    corpus(); negative(); differential();
    if (argc>1) bench();
    return 0;
}
