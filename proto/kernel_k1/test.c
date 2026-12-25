#define _POSIX_C_SOURCE 200809L
#include "proofs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static K1 arena;
static uint8_t buf[65536];
#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "line %d: %s (offset %zu)\n", __LINE__, #test, arena.pos); \
    exit(1); } } while (0)

typedef struct {
    const char *name;
    const uint8_t *wire;
    size_t size;
} Case;
#define CASE(x) {#x, x, sizeof x}
#define COUNT(a) (sizeof(a)/sizeof(*(a)))
static const Case corpus[] = {
    CASE(prop), CASE(pred), CASE(sym), CASE(assoc), CASE(length_append),
    CASE(overflow), CASE(rax), CASE(carry)
};

#define ZERO64 LIT,0,0,0,0,0,0,0,0
#define ONE64 LIT,1,0,0,0,0,0,0,0
#define HIGH64 LIT,0,0,0,0,0,0,0,128
#define MAX64 LIT,255,255,255,255,255,255,255,255
#define FALSE_BIT MSB,ZERO64
#define FALSE_ULT ULT,ONE64,ZERO64
#define TRUE_BIT MSB,HIGH64
#define TEST(name, ...) {name, (const uint8_t[]){__VA_ARGS__}, sizeof((const uint8_t[]){__VA_ARGS__})}
#define BOOL_EQ(x,y) K(0),EQ,BIT,x,y,DECIDE,x,y
#define SUM_CARRY CARRY,MAX64,ONE64
#define WRONG_ULT ULT,ADD,V(1),V(0),ONE64
#define NAT_STEP REC,Fn(N),N,ZERO,N
#define BETA_X APP,Fn(U),V(0),V(0)
static const Case negative[] = {
    TEST("type-in-type", K(0),U,U),
    TEST("level wrap", K(0),U,TYPE,255),
    TEST("Pi universe too low", K(0),U,For(U),V(0)),
    TEST("large inductive field", K(0),U,IND,PI,U,PI,V(1),V(2)),
    TEST("negative field", K(0),U,IND,PI,PI,V(0),WORD,PI,V(1),V(2)),
    TEST("hidden negative", K(0),U,IND,PI,PI,BETA_X,WORD,PI,V(1),V(2)),
    TEST("nonrecursive step", K(0),U,IND,PI,WORD,V(1)),
    TEST("ill-typed domain", K(0),U,PI,ZERO64,WORD),
    TEST("ill-typed body", K(0),U,PI,WORD,ZERO64),
    TEST("bad application", K(0),WORD,APP,Fn(WORD),V(0),WORD),
    TEST("wrong argument", K(0),WORD,APP,Fn(U),ZERO64,ZERO64),
    TEST("unbound variable", K(0),U,V(0)),
    TEST("self reference", K(1),D(0),U,D(0)),
    TEST("context escape", K(0),PI,U,V(0),Fn(U),V(0)),
    TEST("binder capture", K(0),PI,U,PI,U,PI,V(1),V(1),Fn(U),Fn(U),Fn(V(1)),V(0)),
    TEST("forged refl", K(0),EQ,WORD,ZERO64,ONE64,REFL,ZERO64),
    TEST("bad equality carrier", K(0),EQ,WORD,WORD,WORD,REFL,WORD),
    TEST("bad transport", K(0),WORD,SUBST,Fn(U),V(0),REFL,WORD,WORD),
    TEST("invalid substitution", K(0),WORD,SUBST,Fn(U),WORD,ZERO64,ZERO64),
    TEST("wrong induction base", K(1),NATDEF,N,REC,Fn(N),N,WORD,Fn(N),Fn(N),V(0),ZERO,N),
    TEST("wrong IH type", K(1),NATDEF,N,NAT_STEP,Fn(N),Fn(WORD),V(1),ZERO,N),
    TEST("wrong motive", K(1),NATDEF,N,REC,Fn(WORD),N,ZERO,N,Fn(N),Fn(N),V(0),ZERO,N),
    TEST("different numerals", K(1),NATDEF,EQ,N,ZERO,N,SUCC,ZERO,N,REFL,ZERO,N),
    TEST("spurious list head", K(1),NATDEF,N,CONS,ZERO,N,ZERO64),
    TEST("missing list head", K(1),LISTDEF,N,SUCC,ZERO,N),
    TEST("false carry", BOOL_EQ(SUM_CARRY,FALSE_BIT)),
    TEST("false comparison", BOOL_EQ(FALSE_ULT,TRUE_BIT)),
    TEST("wrong overflow test", K(0),For(WORD),For(WORD),Eq(BIT,CF,WRONG_ULT),
        Fn(WORD),Fn(WORD),DECIDE,CF,WRONG_ULT),
    TEST("wrong instruction", K(0),For(WORD),Eq(WORD,DOUBLE,V(0)),Fn(WORD),DECIDE,DOUBLE,V(0)),
    TEST("ill-sorted carry input", K(0),BIT,CARRY,TRUE_BIT,ZERO64),
    TEST("fake bitvector proof", K(0),EQ,U,WORD,WORD,DECIDE,WORD,WORD),
    TEST("unknown opcode", K(0),U,255),
    TEST("unknown version", 'K',2,0,U,WORD),
    TEST("trailing data", K(0),U,WORD,WORD)
};

#define LIT_SUM ADD,MAX64,ONE64
#define Z ZERO,N
static const Case extra[] = {
    TEST("high universe", K(0),TYPE,255,TYPE,254),
    TEST("Pi universe", K(0),TYPE,1,For(U),V(0)),
    TEST("polymorphic list", K(0),For(U),For(V(0)),IND,PI,V(2),PI,V(1),V(2),
         Fn(U),Fn(V(0)),CONS,ZERO,IND,PI,V(2),PI,V(1),V(2),V(0)),
    TEST("transport reduction", K(0),EQ,WORD,SUBST,Fn(U),V(0),REFL,WORD,ZERO64,ZERO64,REFL,ZERO64),
    TEST("maxplusone", K(0),Eq(WORD,LIT_SUM,ZERO64),DECIDE,LIT_SUM,ZERO64),
    TEST("true carry", BOOL_EQ(SUM_CARRY,TRUE_BIT)),
    TEST("concrete add", K(2),NATDEF,ADDDEF,EQ,N,PLUS(Succ(Z),Succ(Z)),
         SUCC,SUCC,ZERO,N,REFL,SUCC,SUCC,ZERO,N)
};

static void limits(void) {
    /* Bound recursion, node count and circuit states independently. */
    const uint8_t start[] = {K(0),U};
    memcpy(buf, start, sizeof start);
    memset(buf+sizeof start, REFL, K1_DEPTH+1);
    CHECK(!k1_check(&arena, buf, sizeof start + K1_DEPTH + 1));
    CHECK(arena.pos == sizeof start + K1_DEPTH);
    size_t p = 0;
    buf[p++] = 'K'; buf[p++] = 1; buf[p++] = 255;
    for (unsigned i = 0; i < 255; ++i) {
        for (unsigned j = 0; j < 12; ++j) {
            if (j != 11) buf[p++] = XOR;
            buf[p++] = LIT; buf[p++] = i; buf[p++] = j;
            memset(buf+p, 0, 6); p += 6;
        }
    }
    buf[p++] = TYPE; buf[p++] = 0; buf[p++] = WORD;
    CHECK(!k1_check(&arena, buf, p));
    CHECK(arena.count == K1_NODES-1);
#define TOO_WIDE SHL1,SHL1,SHL1,SHL1,SHL1,SHL1,SHL1,SHL1,SHL1,V(0)
    const uint8_t large[] = {K(0),For(WORD),Eq(WORD,TOO_WIDE,TOO_WIDE),Fn(WORD),DECIDE,TOO_WIDE,TOO_WIDE};
    CHECK(!k1_check(&arena, large, sizeof large));
    /* Eight delayed copies of input 0 can reach all 256 states; include
     * three more independent inputs and a literal to exercise the fuel cap. */
#define COSTLY XOR,XOR,XOR,XOR,ONE64,V(3),V(2),V(1),SHL1,SHL1,SHL1,SHL1,SHL1,SHL1,SHL1,SHL1,V(0)
    const uint8_t expensive[] = {
        K(0),For(WORD),For(WORD),For(WORD),For(WORD),Eq(WORD,COSTLY,COSTLY),
        Fn(WORD),Fn(WORD),Fn(WORD),Fn(WORD),DECIDE,COSTLY,COSTLY
    };
    CHECK(!k1_check(&arena, expensive, sizeof expensive));
    CHECK(arena.fuel < 32);
}

static uint64_t sample(void) {
    static uint64_t x = UINT64_C(0xc0ffee0110111d);
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return x;
}

static void hardware(uint64_t x, uint64_t y) {
    uint64_t a = x, b = x, c = x;
    unsigned char cf1, cf2, cf3;
    __asm__("addq %0,%0; setc %1" : "+r"(a), "=qm"(cf1) : : "cc");
    __asm__("shlq $1,%0; setc %1" : "+r"(b), "=qm"(cf2) : : "cc");
    __asm__("addq %2,%0; setc %1" : "+r"(c), "=qm"(cf3) : "r"(y) : "cc");
    CHECK(a == b && cf1 == cf2 && a == x+x && cf1 == x>>63);
    CHECK(c == x+y && cf3 == (c < x));
}

static void differential(void) {
    const uint64_t edge[] = {0,1,2,INT64_MAX,UINT64_C(1)<<63,UINT64_MAX};
    for (size_t i = 0; i < COUNT(edge); ++i)
        for (size_t j = 0; j < COUNT(edge); ++j) hardware(edge[i], edge[j]);
    for (int i = 0; i < 100000; ++i) {
        uint64_t x = sample(), y = sample();
        hardware(x, y);
        if (i >= 1024) continue;
        /* Compare concrete bit-blaster reductions with native uint64_t.
         * Repeat with exactly one bit of the claimed answer inverted. */
        uint8_t proof[] = {K(0),EQ,WORD,ADD,ZERO64,ZERO64,ZERO64,DECIDE,ADD,ZERO64,ZERO64,ZERO64};
        enum { LHS=5, RHS=LHS+1+9+9, END=RHS+9 };
        for (int op = ADD; op <= XOR; ++op) {
            uint64_t z = op == ADD ? x+y : x^y;
            proof[LHS] = op;
            memcpy(proof+LHS+2, &x, 8);
            memcpy(proof+LHS+11, &y, 8);
            memcpy(proof+RHS+1, &z, 8);
            memcpy(proof+END+1, proof+LHS, END-LHS);
            CHECK(k1_check(&arena, proof, sizeof proof));
            proof[RHS+1+(i/8)%8] ^= 1u << (i%8);
            memcpy(proof+END+1, proof+LHS, END-LHS);
            CHECK(!k1_check(&arena, proof, sizeof proof));
        }
        uint8_t flag[] = {K(0),EQ,BIT,ULT,ZERO64,ZERO64,FALSE_BIT,DECIDE,ULT,ZERO64,ZERO64,FALSE_BIT};
        for (int op = CARRY; op <= ULT; ++op) {
            flag[LHS] = op;
            memcpy(flag+LHS+2, &x, 8);
            memcpy(flag+LHS+11, &y, 8);
            flag[END] = (op == CARRY ? x+y < x : x < y) << 7;
            memcpy(flag+END+2, flag+LHS, END+1-LHS);
            CHECK(k1_check(&arena, flag, sizeof flag));
            flag[END] ^= 128;
            memcpy(flag+END+2, flag+LHS, END+1-LHS);
            CHECK(!k1_check(&arena, flag, sizeof flag));
        }
    }
}

static void verify(void) {
    size_t cuts = 0;
    for (size_t i = 0; i < COUNT(corpus); ++i) {
        Case p = corpus[i];
        CHECK(k1_check(&arena, p.wire, p.size));
        printf("%-16s %3zu bytes %3u terms %3u nodes\n", p.name,p.size,arena.terms,arena.count);
        for (size_t j = 0; j < p.size; ++j) {
            CHECK(!k1_check(&arena, p.wire, j));
            ++cuts;
        }
    }
    for (size_t i = 0; i < COUNT(extra); ++i) {
        Case p = extra[i];
        if (!k1_check(&arena, p.wire, p.size)) {
            fprintf(stderr, "rejected %s at %zu\n", p.name, arena.pos); exit(1);
        }
    }
    for (size_t i = 0; i < COUNT(negative); ++i) {
        Case p = negative[i];
        if (k1_check(&arena, p.wire, p.size)) {
            fprintf(stderr, "accepted %s\n", p.name); exit(1);
        }
    }
    limits();
    differential();
    printf("additional positives=%zu negative_soundness_rejected=%zu/%zu truncations=%zu\n",
           COUNT(extra),COUNT(negative),COUNT(negative),cuts);
    puts("resource limits, hardware differential and bit-flip tests passed");
}

static double now(void) {
    struct timespec t;
    CHECK(clock_gettime(CLOCK_MONOTONIC, &t) == 0);
    return t.tv_sec + t.tv_nsec * 1e-9;
}

static void bench(void) {
    enum { LOOPS = 10000, TRIALS = 5 };
    double times[TRIALS];
    size_t bytes = 0, terms = 0;
    for (size_t i = 0; i < COUNT(corpus); ++i) bytes += corpus[i].size;
    for (int trial = 0; trial < TRIALS; ++trial) {
        terms = 0;
        double begin = now();
        for (int j = 0; j < LOOPS; ++j) {
            for (size_t i = 0; i < COUNT(corpus); ++i) {
                Case p = corpus[i];
                CHECK(k1_check(&arena, p.wire, p.size));
                terms += arena.terms;
            }
        }
        double t = now() - begin;
        int i = trial;
        while (i > 0 && times[i-1] > t) { times[i] = times[i-1]; --i; }
        times[i] = t;
    }
    printf("arena_bytes=%zu avg_proof_bytes=%.3f proofs=%zu terms=%zu trials=%d\n",
        sizeof arena, (double)bytes/COUNT(corpus), LOOPS*COUNT(corpus), terms, TRIALS);
    printf("median_seconds=%.6f check_terms_per_sec=%.0f\n", times[TRIALS/2],terms/times[TRIALS/2]);
}

int main(int argc, char **argv) {
    if (argc == 1) verify();
    else if (argc == 2 && !strcmp(argv[1], "reject")) {
        const Case *bad = &negative[0];
        return fwrite(bad->wire, 1, bad->size, stdout) != bad->size;
    }
    else if (argc == 2 && !strcmp(argv[1], "bench")) bench();
    else if (argc == 3 && !strcmp(argv[1], "emit")) {
        for (size_t i = 0; i < COUNT(corpus); ++i) if (!strcmp(argv[2], corpus[i].name))
            return fwrite(corpus[i].wire, 1, corpus[i].size, stdout) != corpus[i].size;
        return 2;
    } else return 2;
    return 0;
}
