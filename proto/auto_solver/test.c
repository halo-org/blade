#include "blade.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>

static VC v;
static Result r;
static int cases;
#define REQUIRE(p) do { if (!(p)) { \
    fprintf(stderr, "test %d, line %d: %s\n", cases, __LINE__, #p); exit(1); \
} } while (0)

static void expect(int verdict) {
    ++cases;
    solve(&v,&r);
    REQUIRE(r.verdict == verdict && check(&v,&r));
}

static void write_bits(Word a, uint64_t value) {
    for (int i = 0; i < a.width; ++i) r.model.bit[a.bit[i]] = (value >> i) & 1;
}

static void match(Word a, uint64_t value) {
    for (int i = 0; i < a.width; ++i) assume(&v, value >> i & 1 ? a.bit[i] : -a.bit[i]);
}

static void words(void) {
    /* Check normalization and lowering against native unsigned operators,
       independently of the SAT solver. */
    r.verdict = SAT;
    init(&v);
    Word a = bits(&v,4), b = bits(&v,4);
    Word sum = add(&v,a,b), twice = add(&v,a,a);
    Word x = band(&v,a,b), y = bor(&v,a,b), z = bxor(&v,a,b);
    int less = ule(&v,a,b), eq = same(&v,a,b);
    for (unsigned i = 0; i < 16; ++i) for (unsigned j = 0; j < 16; ++j) {
        ++cases;
        v.nh = 0;
        write_bits(a,i); write_bits(b,j);
        match(sum,i+j); match(twice,2*i);
        match(x,i&j); match(y,i|j); match(z,i^j);
        match(shift(a,j),i<<j); match(shift(a,-(int)j),i>>j);
        assume(&v,i <= j ? less : -less); assume(&v,i == j ? eq : -eq);
        REQUIRE(check(&v,&r));
        assume(&v,i <= j ? -less : less);
        REQUIRE(!check(&v,&r));
    }
    for (int lo = 0; lo <= 17; ++lo) for (int hi = 0; hi <= 17; ++hi) {
        init(&v);
        a = bits(&v,4);
        range(&v,a,lo,hi);
        for (int i = 0; i < 16; ++i) {
            ++cases;
            write_bits(a,i);
            REQUIRE(check(&v,&r) == (lo <= i && i <= hi));
        }
    }
    init(&v);
    a = bits(&v,64);
    range(&v,a,UINT64_MAX,UINT64_MAX);
    match(shift(a,INT_MIN),0); match(shift(a,64),0);
    expect(SAT);
    r.model.bit[a.bit[63]] = 0;
    REQUIRE(!check(&v,&r));
}

static unsigned random_word(void) {
    static unsigned seed = 0x4bf00d21;
    seed = 1664525u * seed + 1013904223u;
    return seed >> 8;
}

static void boolean_oracle(void) {
    /* Random 3-CNF; a 32-bit truth table enumerates all five inputs. */
    for (int trial = 0; trial < 1000; ++trial) {
        init(&v);
        unsigned mask = UINT_MAX, col[5] = {0};
        for (int j = 0; j < 5; ++j) {
            input(&v);
            for (int k = 0; k < 32; ++k) if (k>>j & 1) col[j] |= 1u<<k;
        }
        for (int j = 0; j < 22; ++j) {
            unsigned row = 0;
            int disjunction = -1;
            for (int k = 0; k < 3; ++k) {
                int i = random_word()%5, sign = random_word()&1 ? 1 : -1;
                row |= sign > 0 ? col[i] : ~col[i];
                disjunction = either(&v,disjunction,sign*(i+2));
            }
            mask &= row;
            assume(&v,disjunction);
        }
        expect(mask ? SAT : UNSAT);
    }
}

static void difference_oracle(void) {
    for (int trial = 0; trial < 500; ++trial) {
        init(&v);
        for (int j = 1; j <= 2; ++j) {
            integer(&v);
            assume(&v,le(&v,0,j,3)); assume(&v,le(&v,j,0,3));
        }
        uint64_t mask = (UINT64_C(1)<<49)-1;
        for (int j = 0; j < 8; ++j) {
            uint64_t row = 0;
            int disjunction = -1;
            for (int k = 0; k < 2; ++k) {
                int a = random_word()%3, b = random_word()%3;
                int bound = (int)(random_word()%9)-4, neg = random_word()%2;
                int p = le(&v,a,b,bound);
                disjunction = either(&v,disjunction,neg ? -p : p);
                for (int i = 0; i < 49; ++i) {
                    int val[] = {0,i/7-3,i%7-3};
                    if ((val[a]-val[b] <= bound) != neg) row |= UINT64_C(1)<<i;
                }
            }
            mask &= row;
            assume(&v,disjunction);
        }
        expect(mask ? SAT : UNSAT);
    }
    init(&v);
    int x = integer(&v);
    assume(&v,-le(&v,x,0,INT_MAX));
    expect(SAT);
    REQUIRE(r.model.z[x] > INT_MAX);
    r.model.z[x] = INT64_MIN;
    REQUIRE(!check(&v,&r));
    assume(&v,le(&v,x,0,INT_MIN));
    expect(UNSAT);
}

static void mixed(void) {
    init(&v);
    int x = integer(&v), a = fresh(&v), b = fresh(&v), from = a;
    int less = le(&v,x,0,-1), alias = equal(&v,a,b);
    assume(&v,either(&v,less,alias));
    assume(&v,le(&v,0,x,0));
    /* Arithmetic forces aliasing. Congruence then forces the read through
       a long path of field accesses. Exercise multiword explanation sets. */
    for (int i = 0; i < 80; ++i) {
        a = app(&v,1,a,from);
        b = app(&v,1,b,from);
    }
    Array base = array(2), written = store(&base,a,from);
    int read = select_at(&v,&written,b);
    assume(&v,-equal(&v,read,from));
    expect(UNSAT);
    v.hyp[1] = -v.hyp[1];
    expect(SAT);
}

static void tamper(void) {
    init(&v);
    int p = input(&v);
    assume(&v,p);
    expect(SAT);
    r.model.bit[p] = -1;
    REQUIRE(!check(&v,&r));
    assume(&v,-p);
    expect(UNSAT);
    int len = r.len;
    for (r.len = 0; r.len < len; ++r.len) REQUIRE(!check(&v,&r));
    for (int i = 0; i < len; ++i) {
        int save = r.trace[i];
        r.trace[i] = INT_MIN; REQUIRE(!check(&v,&r));
        r.trace[i] = INT_MAX; REQUIRE(!check(&v,&r));
        r.trace[i] = save;
    }
    r.trace[3] = 1; /* true axiom does not contain the required pivot */
    REQUIRE(!check(&v,&r));
    r.len = P+1; REQUIRE(!check(&v,&r));
    r.verdict = UNKNOWN; REQUIRE(!check(&v,&r));

    init(&v);
    int x = integer(&v), y = integer(&v);
    p = le(&v,x,y,-1);
    assume(&v,p); assume(&v,le(&v,y,x,0));
    expect(UNSAT);
    REQUIRE(r.trace[0] == FARKAS);
    v.node[p].k = 0; /* zero sum, not a contradiction */
    REQUIRE(!check(&v,&r));
    v.node[p].k = -1; v.node[p].y = 0; /* coefficients no longer cancel */
    REQUIRE(!check(&v,&r));

    init(&v);
    x = fresh(&v); y = fresh(&v);
    int u = app(&v,1,x,y), w = app(&v,1,y,x);
    assume(&v,equal(&v,x,y)); assume(&v,-equal(&v,u,w));
    expect(UNSAT);
    REQUIRE(r.trace[0] == EUF);
    v.term[u].f = 2; /* congruence cannot mix different symbols */
    REQUIRE(!check(&v,&r));
    expect(SAT);
    v.term[u].f = 1;
    REQUIRE(!check(&v,&r));

    init(&v);
    x = fresh(&v); y = fresh(&v);
    Array a = array(1), b = store(&a,x,y);
    u = select_at(&v,&b,x);
    assume(&v,-equal(&v,u,y));
    expect(UNSAT);
    REQUIRE(r.trace[0] == EUF);
    v.term[u].x = x;
    REQUIRE(!check(&v,&r));
    expect(SAT);
    v.term[u].x = y;
    REQUIRE(!check(&v,&r));
}

int main(void) {
    words();
    boolean_oracle();
    difference_oracle();
    mixed();
    tamper();
    printf("%d oracle/model/proof cases passed, including hostile certificate tests\n",cases);
    return 0;
}
