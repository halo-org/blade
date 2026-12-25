#include "fixtures.h"
#include "traces.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Arena arena;
static Replay replay;
static size_t negatives, prefixes;

static void require(int ok, int line) {
    if (!ok) {
        fprintf(stderr, "failed at test.c:%d\n", line);
        exit(1);
    }
}
#define CHECK(cond) require(!!(cond), __LINE__)
#define VERIFY(g,p) check_goal(&(g), p, sizeof(p), &arena)
#define REJECT(g,p) do { CHECK(!VERIFY(g,p)); ++negatives; } while (0)
#define BAD(g,...) do { const uint8_t p[] = { __VA_ARGS__ }; REJECT(g,p); } while (0)

static void check_structure(void) {
    for (size_t i = 0; i < COUNT(examples); ++i) {
        const Fixture *f = &examples[i];
        memset(&arena,0xff,sizeof arena);
        CHECK(check_goal(f->goal, f->proof, f->size, &arena));
        for (size_t n = 0; n < f->size; ++n) {
            CHECK(!check_goal(f->goal, f->proof, n, &arena));
            ++prefixes;
        }
        Goal other = *f->goal;
        other.goal.neg ^= 1;
        CHECK(!check_goal(&other, f->proof, f->size, &arena));
        ++negatives;
    }
    printf("goal_fixtures=%zu goal_prefixes_rejected=%zu\n", COUNT(examples), prefixes);
    CHECK(!check_goal(NULL, refl, sizeof refl, &arena));
    CHECK(!check_goal(&reflexive, NULL, 0, &arena));
    CHECK(!check_goal(&reflexive, refl, sizeof refl, NULL));
    BAD(reflexive, 255,0);
    BAD(reflexive, REFL,0, REFL,0);
    BAD(reflexive, LOAD,0); /* stale saved slot */
    BAD(reflexive, SAVE);
    BAD(reflexive, TRANS,0);
    BAD(reflexive, HYP,0);
    BAD(reflexive, REFL,255);
    BAD(reflexive, REFL,0, STEP);
    BAD(reflexive, IH);
    Goal g = reflexive;
    g.objects = 33; REJECT(g,refl);
    g = reflexive; g.atoms = 33; REJECT(g,refl);
    g = reflexive; g.words = 33; REJECT(g,refl);
    g = reflexive; g.hyps = 33; REJECT(g,refl);
    g = reflexive; g.atom[0].op = 255; REJECT(g,refl);
    g = reflexive; g.atom[0].a = g.atom[0].b = 1; REJECT(g,refl);
    g = reflexive; g.obj[0].op = APP; REJECT(g,refl); /* recursive term */
    uint8_t over[3*(STACK+1)];
    for (unsigned i = 0; i <= STACK; ++i) {
        over[3*i] = REFL;
        over[3*i+1] = 0;
        over[3*i+2] = SAVE;
    }
    REJECT(reflexive,over);
    uint8_t deep[2*(STACK+1)];
    for (unsigned i = 0; i <= STACK; ++i) {
        deep[2*i] = REFL;
        deep[2*i+1] = 0;
    }
    REJECT(reflexive,deep);
}

static void check_logic(void) {
    Goal g = resolution;
    g.hyp[1].neg = 0; REJECT(g,resolve); /* missing pivot */
    g = resolution; g.hyp[1].pos |= 1; REJECT(g,resolve); /* opposite pivot survives */
    BAD(implication, HYP,1, HYP,0, HYP,2, RUP,3,2,NEG,3);
    BAD(implication, HYP,0, HYP,1, RUP,2,2,NEG,3);
    BAD(implication, RUP,0,2,NEG,3);
    BAD(implication, RUP,3,2,NEG,3);
    BAD(implication, HYP,0, RUP,1,1,255);
    g = implication; g.goal = (Clause){0,0};
    BAD(g, HYP,0, HYP,1, HYP,2, RUP,3,0);
    g = implication; g.hyp[2].pos = 4; REJECT(g,rup); /* satisfied, not conflict */
    g = predicate; g.obj[4].symbol++; REJECT(g,substitute);
    g = predicate; g.obj[3].arg = 1; REJECT(g,substitute);
    g = predicate; g.atom[7].a++; REJECT(g,substitute);
    g = predicate; g.atom[6].b = 7; REJECT(g,substitute);
    g = predicate; g.atom[2].a = 2; REJECT(g,substitute);
    g = predicate; g.atom[1].a = 2; REJECT(g,substitute);
    g = predicate; g.hyp[0] = (Clause){0,1}; REJECT(g,substitute);
    g = predicate; g.hyp[0].pos |= 2; REJECT(g,substitute);
    g = predicate; g.goal.pos = 1; BAD(g,REFL,0); /* bogus equality */
    BAD(resolution, REFL,4); /* proposition is not an equality */
    BAD(reflexive, FARKAS,0,0);
    BAD(reflexive, BLAST,0,1);
    g = (Goal){ .atoms=32, .hyps=1, .goal={POS(31),0}, .hyp={{POS(31),0}} };
    for (int i = 0; i < 32; ++i) g.atom[i].op = PROP;
    const uint8_t high[] = {HYP,0, RUP,1,1,31};
    CHECK(VERIFY(g,high));
    g.atoms--; REJECT(g,high);
}

static void check_arithmetic(void) {
    Goal g = arithmetic;
    g.atom[2].linear[0] = -1; REJECT(g,bounds); /* equality is not strict */
    g = arithmetic; g.atom[0].op = PROP; REJECT(g,bounds);
    g = arithmetic; g.hyp[0].neg = 1; REJECT(g,bounds);
    BAD(arithmetic, HYP,0, HYP,1, HYP,2, FARKAS,FALSE,3,1,1,1);
    BAD(arithmetic, HYP,0, HYP,1, HYP,2, FARKAS,FALSE,3,0,1,1);
    BAD(arithmetic, FARKAS,FALSE,0);
    BAD(arithmetic, FARKAS,FALSE,255);
    g = (Goal){.atoms=2, .hyps=1, .atom={GE(0,INT32_MIN), GE(0,INT32_MIN)},
                 .hyp={{0,1}}, .goal={0,2}};
    const uint8_t negative[] = {HYP,0, FARKAS,NEG|1,1,1};
    CHECK(VERIFY(g,negative));
    g.goal = (Clause){0,0};
    BAD(g, HYP,0, FARKAS,FALSE,1,254); /* 32-bit sum would wrap */
    g = invariant; g.atom[6].linear[4]++; REJECT(g,induct); /* wrong priming */
    g = invariant; g.atom[4].linear[0]++; REJECT(g,induct); /* false step */
    g = invariant; g.atom[1].linear[0]++; REJECT(g,induct); /* false base */
    g = invariant; g.next = 255; REJECT(g,induct);
    g = invariant; g.split = 6; REJECT(g,induct);
    g = invariant; g.split = 1; REJECT(g,induct);
    BAD(invariant, HYP,0, HYP,1, FARKAS,2,2,1,1); /* base alone */
    g = invariant; g.hyps = 2; g.hyp[0].pos = 64; g.hyp[1].pos = 4;
    BAD(g, HYP,1, STEP, HYP,0); /* using base in step */
    BAD(g, HYP,0, SAVE, HYP,1, STEP, LOAD,0);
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
    Goal g = overflow;
    g.goal.pos = 2;
    const uint8_t add_flag[] = {BLAST,1,0x81};
    CHECK(VERIFY(g,add_flag));
    g = overflow; g.word[3].op = ADD; REJECT(g,carries);
    g = overflow; g.word[1].a = 4; REJECT(g,carries);
    g = overflow; g.word[3].a = 3; REJECT(g,carries);
    g = overflow; g.word[2].b = 2; REJECT(g,carries);
    g = overflow; g.word[4].op = DOUBLE; REJECT(g,carries);
    g = overflow; g.word[0].op = 255; REJECT(g,carries);
    g = overflow; g.atom[0].a = 0; REJECT(g,carries);
    g = overflow; g.atom[0].a = 6; REJECT(g,carries);
    BAD(overflow, BLAST,0,0x80); /* missing first tuple */
    BAD(overflow, BLAST,0,1); /* not closed under carry-out */
    BAD(x86, BLAST,0,0x19); /* nonexistent carry slot */
    g = x86; g.word[2].op = SUB; REJECT(g,scale);
    g = (Goal){.words=6, .atoms=1, .goal={1,0},
        .word={VAR(0), VAR(1), WORD(AND,0,1), WORD(XOR,0,2),
               WORD(NOT,1,0), WORD(AND,0,4)}, .atom={ATOM(WORD_EQ,3,5)}};
    const uint8_t mask[] = {BLAST,0,1};
    CHECK(VERIFY(g,mask));
    g.word[3].op = OR; REJECT(g,mask);
    g = (Goal){.words=4, .atoms=1, .goal={1,0}, .atom={ATOM(WORD_EQ,3,0)},
        .word={VAR(0), {.op=CONST,.constant=0xa1230000b4567890ULL},
               WORD(ADD,0,1), WORD(SUB,2,1)}};
    CHECK(VERIFY(g,scale)); /* (x+c)-c = x */
    g.word[3].b = 0;
    Goal wrong = overflow;
    wrong.word[5].b = 0; /* ~x <u x is not the overflow test */
    for (unsigned i = 0; i < 256; ++i) {
        const uint8_t p[] = {BLAST,0,i};
        CHECK(!VERIFY(g,p));
        CHECK(!VERIFY(wrong,p));
    }
    puts("false_equation_masks_rejected=512 x86_hardware_pairs=100000");
}

/* Exercise bytecode dispatch and index checks against known false goals.
   A countermodel for the first has P,Q,R,S,T all true. For the second,
   x=y=0 satisfies the weakened assumptions. */
static void mutations(void) {
    Goal logic = resolution, lia = arithmetic;
    logic.goal = (Clause){0,16};
    lia.atom[2].linear[0] = -1;
    const Fixture invalid[] = {EXAMPLE(logic,resolve), EXAMPLE(lia,bounds)};
    unsigned count = 0;
    for (unsigned i = 0; i < COUNT(invalid); ++i) {
        Fixture f = invalid[i];
        uint8_t buf[sizeof resolve];
        CHECK(f.size <= sizeof buf);
        for (unsigned j = 0; j < f.size; ++j) {
            memcpy(buf, f.proof, f.size);
            for (unsigned v = 0; v < 256; ++v) if (v != f.proof[j]) {
                buf[j] = v;
                CHECK(!check_goal(f.goal, buf, f.size, &arena));
                ++count;
            }
        }
    }
    CHECK(count >= 9435);
    printf("false_goal_mutations_rejected=%u\n", count);
}

static int holds(Clause c, unsigned model) {
    return (c.pos & model) || (c.neg & ~model);
}

static Clause clause(unsigned i) {
    return (Clause){i & 3, i >> 2};
}

/* Exhaust all two-atom premise pairs and conclusions, including both
   tautological and empty clauses. Check accepted rules by truth table. */
static void truth_tables(void) {
    Goal g = {.atoms=2, .hyps=2, .atom={{.op=PROP}, {.op=PROP}}};
    unsigned accepted[3] = {0};
    for (unsigned i = 0; i < 4096; ++i) {
        g.hyp[0] = clause(i & 15);
        g.hyp[1] = clause((i >> 4) & 15);
        g.goal = clause(i >> 8);
        uint8_t r[] = {HYP,0, HYP,1, RES,0};
        uint8_t u[11] = {HYP,0, HYP,1, RUP,2,0};
        unsigned n = 7;
        for (unsigned j = 0; j < 2; ++j) {
            if (g.goal.pos & POS(j)) u[n++] = j;
            if (g.goal.neg & POS(j)) u[n++] = j | NEG;
        }
        u[6] = n-7;
        for (unsigned k = 0; k < 3; ++k) {
            r[5] = k;
            if (!(k == 2 ? check_goal(&g,u,n,&arena) : VERIFY(g,r))) continue;
            ++accepted[k];
            for (unsigned m = 0; m < 4; ++m)
                CHECK(!holds(g.hyp[0],m) || !holds(g.hyp[1],m) || holds(g.goal,m));
        }
    }
    CHECK(accepted[0] == 64 && accepted[1] == 64 && accepted[2]);
    printf("truth_table_checks=12288 res_accepted=128 rup_accepted=%u\n", accepted[2]);
}


static void check_induction(void) {
    Goal g = assoc;
    g.formal=0; REJECT(g,associativity);
    g=assoc; g.formal=255; REJECT(g,associativity);
    g=assoc; g.formal=2; REJECT(g,associativity);
    g=assoc; g.zero=0; REJECT(g,associativity);
    g=assoc; g.zero=255; REJECT(g,associativity);
    g=assoc; g.successor=3; REJECT(g,associativity);
    g=assoc; g.successor=255; REJECT(g,associativity);
    g=assoc; g.obj[4].arg=1; REJECT(g,associativity);
    g=assoc; g.hyps=1; REJECT(g,associativity);
    g=assoc; g.split=1; REJECT(g,associativity);
    g=assoc; g.next=1; REJECT(g,associativity);
    g=assoc; g.base=2; REJECT(g,associativity);
    g=assoc; g.base=15; REJECT(g,associativity);
    g=assoc; g.obj[9].symbol=2; REJECT(g,associativity);
    g=assoc; g.obj[11].symbol=5; REJECT(g,associativity);
    g=assoc; g.obj[12].arg=3; REJECT(g,associativity);
    g=assoc; g.obj[13].arg=4; REJECT(g,associativity);
    g=assoc; g.obj[16].symbol=0; REJECT(g,associativity);
    g=assoc; g.obj[18].arg=7; REJECT(g,associativity);
    g=assoc; g.obj[1].op=LIST; REJECT(g,associativity);
    g=assoc; g.obj[0].op=ZERO; REJECT(g,associativity);
    g=append; g.obj[13].op=LIST; REJECT(g,length_append);
    g=append; g.obj[14].arg=1; REJECT(g,length_append);
    g=append; g.obj[14].symbol=14; REJECT(g,length_append);
    g=append; g.obj[19].arg=0; REJECT(g,length_append);
    g=append; g.obj[20].arg=19; g.obj[19].symbol=14; REJECT(g,length_append);
    g=append; g.obj[21].arg=7; REJECT(g,length_append);
    g=append; g.obj[22].arg=7; REJECT(g,length_append);
    g=append; g.obj[25].arg=7; REJECT(g,length_append);
    BAD(symmetry,HYP,0,INST,0,0,1); // assumptions cannot be generalized
    BAD(reflexive,REFL,0,INST,0,255,0);
    BAD(reflexive,REFL,0,INST,0,0,255);
    BAD(reflexive,DEF,0);
    // Substitution must reach beneath applications and must preserve symbols.
    g=(Goal){.objects=4,.atoms=2,.obj={{.op=OBJ},{.op=OBJ},{APP,1,0},{APP,1,1}},
             .atom={E(2,2),E(3,3)},.goal={2,0}};
    uint8_t inst[]={REFL,0,INST,1,0,1};
    CHECK(VERIFY(g,inst));
    g.obj[3].symbol=2; REJECT(g,inst);
    g.obj[3].symbol=1; g.obj[3].arg=0; REJECT(g,inst);
}

#define FALSE_TRACE(v,p) do { CHECK(!refute(&(v),p,COUNT(p),&replay)); ++negatives; } while (0)
static size_t check_trace(Trace f) {
    memset(&replay,0xff,sizeof replay);
    size_t steps=refute(f.vc,f.data,f.n,&replay);
    CHECK(steps);
    for (size_t n=0; n<f.n; ++n) {
        CHECK(!refute(f.vc,f.data,n,&replay));
        ++prefixes;
    }
    int bad[64];
    CHECK(f.n+1<=COUNT(bad));
    memcpy(bad,f.data,f.n*sizeof(int)); bad[f.n]=0;
    CHECK(!refute(f.vc,bad,f.n+1,&replay));
    for (size_t j=0; j<f.n; ++j) {
        bad[j]=INT32_MIN;
        CHECK(!refute(f.vc,bad,f.n,&replay));
        bad[j]=f.data[j];
    }
    return steps;
}

static void check_traces(void) {
    size_t goal_prefixes=prefixes;
    for (size_t i=0; i<COUNT(traces); ++i) check_trace(traces[i]);
    Circuit g=slice_vc;
    g.gate[4].k=0; FALSE_TRACE(g,slice_p);
    g=slice_vc; g.gate[4].x=1; FALSE_TRACE(g,slice_p);
    g=slice_vc; g.gate[4].op=4; FALSE_TRACE(g,slice_p);
    g=paths_vc; g.term[6].f++; FALSE_TRACE(g,paths_p);
    g=paths_vc; g.term[6].y--; FALSE_TRACE(g,paths_p);
    g=paths_vc; g.term[6].x=6; FALSE_TRACE(g,paths_p);
    g=frame_vc; g.term[6].guard=0; FALSE_TRACE(g,frame_p);
    g=frame_vc; g.term[6].guard=-2; FALSE_TRACE(g,frame_p);
    g=frame_vc; g.term[6].y=3; FALSE_TRACE(g,frame_p);
    g=copy_vc; g.term[7].x=6; FALSE_TRACE(g,copy_p);
    g=copy_vc; g.term[8].guard=INT32_MIN; FALSE_TRACE(g,copy_p);
    g=copy_vc; g.gate[1].op=4; FALSE_TRACE(g,copy_p);
    g=copy_vc; g.n=BVARS+1; FALSE_TRACE(g,copy_p);
    g=copy_vc; g.nt=TERMS+1; FALSE_TRACE(g,copy_p);
    g=copy_vc; g.nh=-1; FALSE_TRACE(g,copy_p);
    printf("trace_fixtures=%zu trace_prefixes_rejected=%zu\n",COUNT(traces),prefixes-goal_prefixes);
}

/* Exercise the largest variable ID and replay a learned clause. A true
   conjunction implies both inputs; a false XOR needs equal inputs. */
static void check_wide_gates(void) {
    Circuit g = {.n=BVARS, .nh=2, .hyp={BVARS, -(BVARS-1)},
                 .gate={[BVARS]={G_AND, BVARS-1, BVARS-2, 0}}};
    const int derive[] = {CHAIN,5,-BVARS,2,0, CHAIN,7,-(BVARS-1),6,0};
    CHECK(check_trace((Trace){&g,derive,COUNT(derive)})==2);
    g.hyp[1] = BVARS-1;
    FALSE_TRACE(g,derive);

    g.gate[BVARS].op = G_XOR;
    g.nh = 3;
    g.hyp[0] = -BVARS; g.hyp[1] = -(BVARS-1); g.hyp[2] = BVARS-2;
    const int mismatch[] = {CHAIN,5,-BVARS,6,-(BVARS-1),7,BVARS-2,8,0};
    CHECK(check_trace((Trace){&g,mismatch,COUNT(mismatch)})==1);
    g.hyp[2] = -(BVARS-2);
    FALSE_TRACE(g,mismatch);
}

int main(int argc, char **argv) {
    if (argc >= 2) {
        FILE *f = fopen(argv[1], "wb");
        if (argc==3) {
            CHECK(f && fwrite(&copy_vc,sizeof copy_vc,1,f)==1 && !fclose(f));
            CHECK(fwrite(copy_p,sizeof copy_p,1,stdout)==1);
            return 0;
        }
        CHECK(f && fwrite(&invariant,sizeof invariant,1,f)==1 && !fclose(f));
        CHECK(fwrite(induct, sizeof induct, 1, stdout) == 1);
        return 0;
    }
    check_structure();
    check_induction();
    check_traces();
    check_wide_gates();
    check_logic();
    check_arithmetic();
    check_machine();
    check_bitvectors();
    mutations();
    truth_tables();
    CHECK(negatives >= 137 && prefixes >= 313);
    printf("attacks_rejected=%zu strict_prefixes_rejected=%zu\n", negatives, prefixes);
    return 0;
}
