#include "fixtures.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static K3Arena arena;
static size_t negatives;

static void require(int ok, int line) {
    if (!ok) {
        fprintf(stderr, "failed at test.c:%d\n", line);
        exit(1);
    }
}
#define CHECK(cond) require(!!(cond), __LINE__)
#define VERIFY(g,p) k3_check(&(g), p, sizeof(p), &arena)
#define REJECT(g,p) do { CHECK(!VERIFY(g,p)); ++negatives; } while (0)
#define BAD(g,...) do { const uint8_t p[] = { __VA_ARGS__ }; REJECT(g,p); } while (0)

static void check_structure(void) {
    size_t truncations = 0, missing = 0;
    for (size_t i = 0; i < COUNT(examples); ++i) {
        const Fixture *f = &examples[i];
        uint8_t vc[2048];
        size_t len = encode(f->goal, vc);
        K3Goal decoded;
        memset(&arena, 0xff, sizeof arena);
        CHECK(k3_decode(&decoded, vc, len));
        CHECK(k3_check(&decoded, f->proof, f->size, &arena));
        for (size_t j = 0; j < len; ++j) {
            CHECK(!k3_decode(&decoded, vc, j));
            ++missing;
        }
        CHECK(!k3_decode(&decoded, vc, len+1));
        for (unsigned j = 0; j < 4; ++j) {
            uint8_t tmp = vc[j];
            vc[j] = 33;
            CHECK(!k3_decode(&decoded, vc, len));
            vc[j] = tmp;
        }
        CHECK(k3_check(f->goal, f->proof, f->size, &arena));
        for (size_t n = 0; n < f->size; ++n) {
            CHECK(!k3_check(f->goal, f->proof, n, &arena));
            ++truncations;
        }
        K3Goal other = *f->goal;
        other.goal.neg ^= 1;
        CHECK(!k3_check(&other, f->proof, f->size, &arena));
        ++negatives;
    }
    printf("statement_prefixes_rejected=%zu\n", missing);
    printf("fixtures=%zu strict_prefixes_rejected=%zu\n", COUNT(examples), truncations);
    CHECK(!k3_check(NULL, refl, sizeof refl, &arena));
    CHECK(!k3_check(&reflexive, NULL, 0, &arena));
    CHECK(!k3_check(&reflexive, refl, sizeof refl, NULL));
    BAD(reflexive, 255,0);
    BAD(reflexive, K3_REFL,0, K3_REFL,0);
    BAD(reflexive, K3_LOAD,0); /* stale saved slot */
    BAD(reflexive, K3_SAVE);
    BAD(reflexive, K3_TRANS,0);
    BAD(reflexive, K3_HYP,0);
    BAD(reflexive, K3_REFL,255);
    BAD(reflexive, K3_REFL,0, K3_STEP);
    BAD(reflexive, K3_IH);
    K3Goal g = reflexive;
    g.objects = 33; REJECT(g,refl);
    g = reflexive; g.atoms = 33; REJECT(g,refl);
    g = reflexive; g.words = 33; REJECT(g,refl);
    g = reflexive; g.hyps = 33; REJECT(g,refl);
    g = reflexive; g.atom[0].op = 255; REJECT(g,refl);
    g = reflexive; g.atom[0].a = g.atom[0].b = 1; REJECT(g,refl);
    g = reflexive; g.obj[0].op = K3_APP; REJECT(g,refl); /* recursive term */
    uint8_t over[3*(K3_STACK+1)];
    for (unsigned i = 0; i <= K3_STACK; ++i) {
        over[3*i] = K3_REFL;
        over[3*i+1] = 0;
        over[3*i+2] = K3_SAVE;
    }
    REJECT(reflexive,over);
    uint8_t deep[2*(K3_STACK+1)];
    for (unsigned i = 0; i <= K3_STACK; ++i) {
        deep[2*i] = K3_REFL;
        deep[2*i+1] = 0;
    }
    REJECT(reflexive,deep);
}

static void check_logic(void) {
    K3Goal g = resolution;
    g.hyp[1].neg = 0; REJECT(g,resolve); /* missing pivot */
    g = resolution; g.hyp[1].pos |= 1; REJECT(g,resolve); /* opposite pivot survives */
    BAD(implication, K3_HYP,1, K3_HYP,0, K3_HYP,2, K3_RUP,3,2,K3_NEG,3);
    BAD(implication, K3_HYP,0, K3_HYP,1, K3_RUP,2,2,K3_NEG,3);
    BAD(implication, K3_RUP,0,2,K3_NEG,3);
    BAD(implication, K3_RUP,3,2,K3_NEG,3);
    BAD(implication, K3_HYP,0, K3_RUP,1,1,255);
    g = implication; g.goal = (K3Clause){0,0};
    BAD(g, K3_HYP,0, K3_HYP,1, K3_HYP,2, K3_RUP,3,0);
    g = implication; g.hyp[2].pos = 4; REJECT(g,rup); /* satisfied, not conflict */
    g = predicate; g.obj[4].symbol++; REJECT(g,substitute);
    g = predicate; g.obj[3].arg = 1; REJECT(g,substitute);
    g = predicate; g.atom[7].a++; REJECT(g,substitute);
    g = predicate; g.atom[6].b = 7; REJECT(g,substitute);
    g = predicate; g.atom[2].a = 2; REJECT(g,substitute);
    g = predicate; g.atom[1].a = 2; REJECT(g,substitute);
    g = predicate; g.hyp[0] = (K3Clause){0,1}; REJECT(g,substitute);
    g = predicate; g.hyp[0].pos |= 2; REJECT(g,substitute);
    g = predicate; g.goal.pos = 1; BAD(g,K3_REFL,0); /* bogus equality */
    BAD(resolution, K3_REFL,4); /* proposition is not an equality */
    BAD(reflexive, K3_FARKAS,0,0);
    BAD(reflexive, K3_BLAST,0,1);
    g = (K3Goal){ .atoms=32, .hyps=1, .goal={POS(31),0}, .hyp={{POS(31),0}} };
    for (int i = 0; i < 32; ++i) g.atom[i].op = K3_PROP;
    const uint8_t high[] = {K3_HYP,0, K3_RUP,1,1,31};
    CHECK(VERIFY(g,high));
    g.atoms--; REJECT(g,high);
}

static void check_arithmetic(void) {
    K3Goal g = arithmetic;
    g.atom[2].linear[0] = -1; REJECT(g,bounds); /* equality is not strict */
    g = arithmetic; g.atom[0].op = K3_PROP; REJECT(g,bounds);
    g = arithmetic; g.hyp[0].neg = 1; REJECT(g,bounds);
    BAD(arithmetic, K3_HYP,0, K3_HYP,1, K3_HYP,2, K3_FARKAS,K3_FALSE,3,1,1,1);
    BAD(arithmetic, K3_HYP,0, K3_HYP,1, K3_HYP,2, K3_FARKAS,K3_FALSE,3,0,1,1);
    BAD(arithmetic, K3_FARKAS,K3_FALSE,0);
    BAD(arithmetic, K3_FARKAS,K3_FALSE,255);
    g = (K3Goal){.atoms=2, .hyps=1, .atom={GE(0,INT32_MIN), GE(0,INT32_MIN)},
                 .hyp={{0,1}}, .goal={0,2}};
    const uint8_t negative[] = {K3_HYP,0, K3_FARKAS,K3_NEG|1,1,1};
    CHECK(VERIFY(g,negative));
    g.goal = (K3Clause){0,0};
    BAD(g, K3_HYP,0, K3_FARKAS,K3_FALSE,1,254); /* 32-bit sum would wrap */
    g = invariant; g.atom[6].linear[4]++; REJECT(g,induct); /* wrong priming */
    g = invariant; g.atom[4].linear[0]++; REJECT(g,induct); /* false step */
    g = invariant; g.atom[1].linear[0]++; REJECT(g,induct); /* false base */
    g = invariant; g.next = 255; REJECT(g,induct);
    g = invariant; g.split = 6; REJECT(g,induct);
    g = invariant; g.split = 1; REJECT(g,induct);
    BAD(invariant, K3_HYP,0, K3_HYP,1, K3_FARKAS,2,2,1,1); /* base alone */
    g = invariant; g.hyps = 2; g.hyp[0].pos = 64; g.hyp[1].pos = 4;
    BAD(g, K3_HYP,1, K3_STEP, K3_HYP,0); /* using base in step */
    BAD(g, K3_HYP,0, K3_SAVE, K3_HYP,1, K3_STEP, K3_LOAD,0);
}

extern uint64_t lea_scaled(uint64_t), lea_pair(uint64_t);
extern const uint8_t scaled_bytes[], pair_bytes[];

static void check_machine(void) {
    const uint8_t scaled[] = {0x48,0x8d,0x04,0x7d,0,0,0,0,0xc3};
    const uint8_t pair[] = {0x48,0x8d,0x04,0x3f,0xc3};
    CHECK(!memcmp(scaled, scaled_bytes, sizeof scaled));
    CHECK(!memcmp(pair, pair_bytes, sizeof pair));
    uint64_t x = 1;
    const uint64_t edge[] = {0,1,INT64_MAX,POS(31),UINT64_C(1)<<63,UINT64_MAX};
    for (unsigned i = 0; i < 100000; ++i) {
        x ^= x << 13;
        x ^= x >> 7;
        x ^= x << 17;
        uint64_t v = i < COUNT(edge) ? edge[i] : x;
        CHECK(lea_scaled(v) == (v << 1));
        CHECK(lea_pair(v) == (v + v));
        uint64_t y = x * UINT64_C(37);
        CHECK((v+y < v) == (~v < y));
    }
}

static void check_bitvectors(void) {
    K3Goal g = overflow;
    g.goal.pos = 2;
    const uint8_t add_flag[] = {K3_BLAST,1,0x81};
    CHECK(VERIFY(g,add_flag));
    g = overflow; g.word[3].op = K3_ADD; REJECT(g,carries);
    g = overflow; g.word[1].a = 4; REJECT(g,carries);
    g = overflow; g.word[3].a = 3; REJECT(g,carries);
    g = overflow; g.word[2].b = 2; REJECT(g,carries);
    g = overflow; g.word[4].op = K3_DOUBLE; REJECT(g,carries);
    g = overflow; g.word[0].op = 255; REJECT(g,carries);
    g = overflow; g.atom[0].a = 0; REJECT(g,carries);
    g = overflow; g.atom[0].a = 6; REJECT(g,carries);
    BAD(overflow, K3_BLAST,0,0x80); /* missing first tuple */
    BAD(overflow, K3_BLAST,0,1); /* not closed under carry-out */
    BAD(x86, K3_BLAST,0,0x19); /* nonexistent carry slot */
    g = x86; g.word[2].op = K3_SUB; REJECT(g,scale);
    g = (K3Goal){.words=6, .atoms=1, .goal={1,0},
        .word={VAR(0), VAR(1), WORD(K3_AND,0,1), WORD(K3_XOR,0,2),
               WORD(K3_NOT,1,0), WORD(K3_AND,0,4)}, .atom={ATOM(K3_WORD_EQ,3,5)}};
    const uint8_t mask[] = {K3_BLAST,0,1};
    CHECK(VERIFY(g,mask));
    g.word[3].op = K3_OR; REJECT(g,mask);
    g = (K3Goal){.words=4, .atoms=1, .goal={1,0}, .atom={ATOM(K3_WORD_EQ,3,0)},
        .word={VAR(0), {.op=K3_CONST,.constant=0xa1230000b4567890ULL},
               WORD(K3_ADD,0,1), WORD(K3_SUB,2,1)}};
    CHECK(VERIFY(g,scale)); /* (x+c)-c = x */
    uint8_t vc[2048];
    K3Goal decoded;
    CHECK(k3_decode(&decoded, vc, encode(&g,vc)));
    CHECK(decoded.word[1].constant == g.word[1].constant && VERIFY(decoded,scale));
    g.word[3].b = 0;
    K3Goal wrong = overflow;
    wrong.word[5].b = 0; /* ~x <u x is not the overflow test */
    for (unsigned i = 0; i < 256; ++i) {
        const uint8_t p[] = {K3_BLAST,0,i};
        CHECK(!VERIFY(g,p));
        CHECK(!VERIFY(wrong,p));
    }
    puts("false_equation_masks_rejected=512 x86_hardware_pairs=100000");
}

/* Exercise bytecode dispatch and index checks against known false goals.
   A countermodel for the first has P,Q,R,S,T all true. For the second,
   x=y=0 satisfies the weakened assumptions. */
static void mutations(void) {
    K3Goal logic = resolution, lia = arithmetic;
    logic.goal = (K3Clause){0,16};
    lia.atom[2].linear[0] = -1;
    const Fixture invalid[] = {EXAMPLE(logic,resolve), EXAMPLE(lia,bounds)};
    unsigned count = 0;
    for (unsigned i = 0; i < COUNT(invalid); ++i) {
        Fixture f = invalid[i];
        uint8_t buf[sizeof resolve];
        for (unsigned j = 0; j < f.size; ++j) {
            memcpy(buf, f.proof, f.size);
            for (unsigned v = 0; v < 256; ++v) if (v != f.proof[j]) {
                buf[j] = v;
                CHECK(!k3_check(f.goal, buf, f.size, &arena));
                ++count;
            }
        }
    }
    printf("false_goal_mutations_rejected=%u\n", count);
}

static int holds(K3Clause c, unsigned model) {
    return (c.pos & model) || (c.neg & ~model);
}

static K3Clause clause(unsigned i) {
    return (K3Clause){i & 3, i >> 2};
}

/* Exhaust all two-atom premise pairs and conclusions, including both
   tautological and empty clauses. Check accepted rules by truth table. */
static void truth_tables(void) {
    K3Goal g = {.atoms=2, .hyps=2, .atom={{.op=K3_PROP}, {.op=K3_PROP}}};
    unsigned accepted[3] = {0};
    for (unsigned i = 0; i < 4096; ++i) {
        g.hyp[0] = clause(i & 15);
        g.hyp[1] = clause((i >> 4) & 15);
        g.goal = clause(i >> 8);
        uint8_t r[] = {K3_HYP,0, K3_HYP,1, K3_RES,0};
        uint8_t u[11] = {K3_HYP,0, K3_HYP,1, K3_RUP,2,0};
        unsigned n = 7;
        for (unsigned j = 0; j < 2; ++j) {
            if (g.goal.pos & POS(j)) u[n++] = j;
            if (g.goal.neg & POS(j)) u[n++] = j | K3_NEG;
        }
        u[6] = n-7;
        for (unsigned k = 0; k < 3; ++k) {
            r[5] = k;
            if (!(k == 2 ? k3_check(&g,u,n,&arena) : VERIFY(g,r))) continue;
            ++accepted[k];
            for (unsigned m = 0; m < 4; ++m)
                CHECK(!holds(g.hyp[0],m) || !holds(g.hyp[1],m) || holds(g.goal,m));
        }
    }
    CHECK(accepted[0] == 64 && accepted[1] == 64 && accepted[2]);
    printf("truth_table_checks=12288 res_accepted=128 rup_accepted=%u\n", accepted[2]);
}

int main(int argc, char **argv) {
    if (argc == 2) {
        FILE *f = fopen(argv[1], "wb");
        uint8_t vc[2048];
        size_t len = encode(&invariant, vc);
        CHECK(f && fwrite(vc, len, 1, f) == 1 && !fclose(f));
        CHECK(fwrite(induct, sizeof induct, 1, stdout) == 1);
        return 0;
    }
    check_structure();
    check_logic();
    check_arithmetic();
    check_machine();
    check_bitvectors();
    mutations();
    truth_tables();
    printf("negative_soundness_rejected=%zu\n", negatives);
    return 0;
}
