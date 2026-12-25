#define _POSIX_C_SOURCE 200809L
#include "vcgen.h"
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CHECK(c) do { if (!(c)) { \
    fprintf(stderr, "%s:%d: %s failed\n", __FILE__, __LINE__, #c); exit(1); \
} } while (0)

#define K(v) {LITERAL, v}
#define XX {X, 0}
#define NN {N, 0}
#define PP {P, 0}
#define QQ {Q, 0}
#define RR {RESULT, 0}
#define V(i) {LOCAL + (i), 0}
#define C(a,op,b) {op, a, b, 0}
#define J(b,v) {b, v, K(0)}
#define RETURN(v) {RET, v, K(0)}

/* Succinct MIR fixtures; counts are independent expected goal counts,
 * including both overflow directions in a single range implication. */
static const Function suite[] = {
    {.name="increment", .count=1, .requires={C(XX,LT,K(INT32_MAX))},
     .ensures={{EQ, RR, XX, 1}},
     .block={{.code={{ADD, XX, K(1)}}, .yes=RETURN(V(0))}}},
    {.name="decrement", .count=1, .requires={C(XX,GT,K(INT32_MIN))},
     .ensures={{EQ, RR, XX, -1}},
     .block={{.code={{SUB, XX, K(1)}}, .yes=RETURN(V(0))}}},
    {.name="square", .count=1, .requires={C(XX,GE,K(-46340)), C(XX,LE,K(46340))},
     .ensures={C(RR,GE,K(0))},
     .block={{.code={{MUL, XX, XX}}, .yes=RETURN(V(0))}}},
    {.name="quotient", .count=1, .requires={C(NN,GT,K(0)), C(XX,GE,K(0))},
     .ensures={C(RR,GE,K(0))},
     .block={{.code={{DIV, XX, NN}}, .yes=RETURN(V(0))}}},
    {.name="wrap", .count=1, .requires={C(NN,GT,K(0)), C(XX,GE,K(0))},
     .ensures={C(RR,GE,K(0)), C(RR,LT,NN)},
     .block={{.code={{REM, XX, NN}}, .yes=RETURN(V(0))}}},
    {.name="one_hot", .count=1, .requires={C(XX,GE,K(0)), C(XX,LT,K(31))},
     .ensures={C(RR,GT,K(0))},
     .block={{.code={{SHL, K(1), XX}}, .yes=RETURN(V(0))}}},
    {.name="sign", .count=1, .ensures={C(RR,GE,K(-1)), C(RR,LE,K(0))},
     .block={{.code={{SHR, XX, K(31)}}, .yes=RETURN(V(0))}}},
    {.name="fixed_clip", .count=1,
     .requires={C(NN,EQ,K(16)), C(XX,GE,K(0)), C(XX,LT,K(16))}, .ensures={C(RR,GE,K(0))},
     .block={{.code={{LOAD, XX, K(0)}}, .branch=C(V(0),GE,K(0)),
              .yes=RETURN(V(0)), .no=RETURN(K(0))}}},
    {.name="last_or", .count=2,
     .block={{.branch=C(NN,GT,K(0)), .yes=J(1,K(0)), .no=RETURN(XX)},
             {.code={{SUB, NN, K(1)}, {LOAD, V(0), K(0)}}, .yes=RETURN(V(1))}}},
    {.name="suffix", .count=1, .requires={C(XX,GE,K(0)), C(XX,LE,NN)},
     .ensures={C(RR,GE,K(0)), C(RR,LE,NN)},
     .block={{.code={{SLICE, XX, NN}}, .yes=RETURN(V(0))}}},
    {.name="absolute", .count=2, .requires={C(XX,GT,K(INT32_MIN))}, .ensures={C(RR,GE,K(0))},
     .block={{.branch=C(XX,LT,K(0)), .yes=J(1,XX), .no=RETURN(XX)},
             {.code={{SUB, K(0), PP}}, .yes=RETURN(V(0))}}},
    {.name="clamp", .count=3, .ensures={C(RR,GE,K(0)), C(RR,LE,NN)},
     .block={{.branch=C(XX,LT,K(0)), .yes=J(2,K(0)), .no=J(1,XX)},
             {.branch=C(PP,GT,NN), .yes=J(2,NN), .no=J(2,PP)},
             {.yes=RETURN(PP)}}},
    {.name="count_up", .count=3, .requires={C(NN,LE,K(64))}, .ensures={C(RR,EQ,NN)},
     .block={{.yes=J(1,K(0))},
             {.invariant={C(PP,GE,K(0)), C(PP,LE,NN)}, .high=NN, .low=PP,
              .branch=C(PP,LT,NN), .yes=J(2,PP), .no=RETURN(PP)},
             {.code={{ADD, PP, K(1)}}, .yes=J(1,V(0))}}},
    {.name="scan_down", .count=3, .requires={C(NN,LE,K(64))}, .ensures={C(RR,EQ,K(0))},
     .block={{.yes=J(1,NN)},
             {.invariant={C(PP,GE,K(0)), C(PP,LE,NN)}, .high=PP, .low=K(0),
              .branch=C(PP,GT,K(0)), .yes=J(2,PP), .no=RETURN(PP)},
             {.code={{SUB, PP, K(1)}, {LOAD, V(0), K(0)}}, .yes=J(1,V(0))}}},
    {.name="lockstep", .count=3, .requires={C(NN,LE,K(64))}, .ensures={C(RR,EQ,NN)},
     .block={{.yes=J(1,K(0))},
             {.invariant={C(PP,GE,K(0)), C(PP,LE,NN), C(PP,EQ,QQ)}, .high=NN, .low=PP,
              .branch=C(PP,LT,NN), .yes={2, QQ, PP}, .no=RETURN(QQ)},
             {.code={{ADD, PP, K(1)}, {ADD, QQ, K(1)}}, .yes={1, V(1), V(0)}}}},

    /* Ten negative cases. */
    {.name="past_end", .count=1, .requires={C(XX,GE,K(0)), C(XX,LE,NN)},
     .block={{.code={{LOAD, XX, K(0)}}, .yes=RETURN(V(0))}}},
    {.name="reversed_slice", .count=1, .requires={C(XX,GE,K(0)), C(XX,LE,NN)},
     .block={{.code={{SLICE, NN, XX}}, .yes=RETURN(V(0))}}},
    {.name="inclusive_size", .count=2,
     .block={{.branch=C(XX,GE,K(0)), .yes=J(1,XX), .no=RETURN(K(0))},
             {.code={{ADD, PP, K(1)}}, .yes=RETURN(V(0))}}},
    {.name="predecessor", .count=1, .requires={C(XX,LT,K(0))},
     .block={{.code={{SUB, XX, K(1)}}, .yes=RETURN(V(0))}}},
    {.name="mean_without_first", .count=1, .requires={C(NN,GT,K(0))},
     .block={{.code={{SUB, NN, K(1)}, {DIV, XX, V(0)}}, .yes=RETURN(V(1))}}},
    {.name="div_by_minus_one", .count=1, .requires={C(XX,LT,K(0))},
     .block={{.code={{DIV, XX, K(-1)}}, .yes=RETURN(V(0))}}},
    {.name="full_width", .count=1, .requires={C(NN,LE,K(32))},
     .block={{.code={{SHR, XX, NN}}, .yes=RETURN(V(0))}}},
    {.name="stride_two", .count=3, .requires={C(NN,LE,K(64))},
     .block={{.yes=J(1,K(0))},
             {.invariant={C(PP,GE,K(0)), C(PP,LE,NN)}, .high=NN, .low=PP,
              .branch=C(PP,LT,NN), .yes=J(2,PP), .no=RETURN(PP)},
             {.code={{ADD, PP, K(2)}}, .yes=J(1,V(0))}}},
    {.name="stall_on_zero", .count=3, .requires={C(NN,LE,K(64))},
     .block={{.yes=J(1,K(0))},
             {.invariant={C(PP,GE,K(0)), C(PP,LE,NN)}, .high=NN, .low=PP,
              .branch=C(PP,LT,NN), .yes=J(2,PP), .no=RETURN(PP)},
             {.code={{LOAD, PP, K(0)}, {ADD, PP, K(1)}}, .branch=C(V(0),EQ,K(0)),
              .yes=J(1,PP), .no=J(1,V(1))}}},
    {.name="rare_off_by_one", .count=3, .ensures={C(RR,EQ,XX)},
     .block={{.branch=C(XX,GT,K(173141)), .yes=J(1,XX), .no=RETURN(XX)},
             {.branch=C(PP,LT,K(173143)), .yes=J(2,PP), .no=RETURN(PP)},
             {.code={{SUB, PP, K(1)}}, .yes=RETURN(V(0))}}}
};

enum { VALID = 15, BUGS = 10, TOTAL = VALID + BUGS };
_Static_assert(sizeof suite / sizeof *suite == TOTAL, "corpus size");
static const int counts[TOTAL] = {
    2,2,2,3,4,3,3,3,2,3,3,6,8,9,11, 1,1,1,1,3,2,1,7,11,4
};
static const int simple[TOTAL] = {
    1,0,0,0,0,0,0,2,0,0,1,5,2,1,3, 0,0,0,0,0,0,0,2,4,2
};
static const Kind bugs[BUGS] = {
    INDEX, WINDOW, RANGE, RANGE, NONZERO, RANGE, SHIFT, PRESERVE, DECREASE, POST
};

static int validate(const Function *f, const Plan *p, Witness w, Kind expected) {
    Witness again;
    CHECK(w.site.kind == expected);
    CHECK(replay(f, w.input, 256, &again) == VIOLATION);
    CHECK(again.site.kind == expected && again.lhs == w.lhs && again.rhs == w.rhs);
    int id = refute(p, again.input, again.p, again.q, &again.site);
    CHECK(id >= 0 && !p->vc[id].syntactic);
    return id;
}

static void run_suite(void) {
    const int32_t extremes[] = {INT32_MIN, INT32_MAX, -46341, 46341, 173142};
    for (int i = 0; i < TOTAL; i++) {
        const Function *f = &suite[i];
        Plan p;
        Feedback out;
        CHECK(generate(f, &p));
        CHECK(p.count == counts[i]);
        int syntactic = 0;
        for (int j = 0; j < p.count; j++) syntactic += p.vc[j].syntactic;
        CHECK(syntactic == simple[i]);
        bool found = find_bug(f, &p, 42, &out);
        printf("%-21s vcs=%2d ran=%3u", f->name, p.count, out.ran);
        CHECK(out.ran && !out.exhausted);
        CHECK(found == (i >= VALID));
        if (found) {
            CHECK(out.uncertain);
            Witness w = out.witness;
            int id = validate(f, &p, w, bugs[i-VALID]);
            printf(" vc%d %s b%d.%d x=%d n=%d buf=(%d,%d)* lhs=%" PRId64 " rhs=%" PRId64,
                   id, kind_name(w.site.kind), w.site.block, w.site.pc, w.input.x,
                   w.input.n, w.input.even, w.input.odd, w.lhs, w.rhs);
        }
        puts("");
        /* Cross-check implications and concrete failures on a second grid,
         * including arbitrary induction states, outside the feedback loop. */
        for (int n = 0; n <= 33; n++) {
            for (int j = -5; j <= 40; j++) {
                int x = j < 0 ? extremes[-1-j] : j-4;
                Input in = {x, n, x, -n};
                Witness w;
                Outcome result = replay(f, in, 256, &w);
                CHECK(result != FUEL);
                if (i < VALID) {
                    CHECK(result != VIOLATION);
                    CHECK(refute(&p, in, x, x, NULL) == -1);
                } else if (result == VIOLATION) validate(f, &p, w, bugs[i-VALID]);
            }
        }
    }
}

static void fails(Function f, Input in, Kind k) {
    Plan p;
    Witness w;
    CHECK(generate(&f, &p));
    CHECK(replay(&f, in, 256, &w) == VIOLATION);
    validate(&f, &p, w, k);
}

static void invalid(Function f) {
    Plan p;
    CHECK(!generate(&f, &p));
    CHECK(!p.count && !p.terms);
}

static void edge_cases(void) {
    Function loop = suite[12];
    Input zero = {0};
    Witness w;
    CHECK(replay(&loop, zero, 1, &w) == FUEL);
    CHECK(replay(&loop, (Input){.n=-1}, 32, &w) == EXCLUDED);
    loop.block[0].yes.p = (Ref)K(-1);
    fails(loop, zero, INIT);
    loop = suite[12];
    loop.block[1].high = (Ref)K(-1);
    fails(loop, zero, NONNEG);
    loop.block[1].high = (Ref){0};
    invalid(loop);
    loop = suite[12];
    loop.block[1].invariant[0].rel = END;
    loop.block[1].invariant[1].rel = END;
    invalid(loop); /* unannotated cycle */
    loop = suite[12];
    loop.block[2].invariant[0] = (Pred)C(PP,GE,K(0));
    loop.block[2].high = (Ref)NN;
    loop.block[2].low = (Ref)PP;
    invalid(loop); /* two cutpoints within a cycle */

    Function f = suite[0];
    f.block[0].code[0].a = (Ref)V(0);
    invalid(f); /* use before definition */
    f = suite[0];
    f.block[0].yes.to = 3;
    invalid(f);
    f = suite[0];
    f.ensures[0].b = (Ref)PP;
    invalid(f);
    f = suite[0];
    f.requires[0].rel = END;
    f.ensures[0].rel = END;
    f.block[0].code[0] = (Inst){MUL, XX, XX};
    fails(f, (Input){.x=46341}, RANGE);
    f.block[0].code[0] = (Inst){SHL, K(1), XX};
    fails(f, (Input){.x=-1}, SHIFT);
    fails(f, (Input){.x=31}, RANGE);
    f.block[0].code[0] = (Inst){REM, XX, K(-1)};
    fails(f, (Input){.x=INT32_MIN}, RANGE);
    f.block[0].code[0] = (Inst){LOAD, XX, K(0)};
    fails(f, (Input){.x=-1, .n=1}, INDEX);
    f.ensures[0] = (Pred)C(RR,GE,K(0));
    fails(f, (Input){.x=1, .n=2, .odd=-9}, POST);
    f = suite[14];
    f.block[2].yes.q = (Ref)PP;
    fails(f, (Input){.n=1}, PRESERVE);

    /* A deliberately exponential DAG exceeds bounded storage. */
    f = (Function){.count=BLOCKS, .ensures={C(RR,GE,K(0))}};
    for (int i = 0; i < BLOCKS-1; i++) {
        f.block[i].branch = (Pred)C(XX,EQ,K(i));
        f.block[i].yes = (Edge)J(i+1,XX);
        f.block[i].no = (Edge)J(i+1,NN);
    }
    f.block[BLOCKS-1].yes = (Edge)RETURN(PP);
    invalid(f);
}

static void cross_check_ops(void) {
    static const int32_t table[] = {
        INT32_MIN, -46341, -32, -1, 0, 1, 2, 31, 32, 46341, INT32_MAX
    };
    /* Compare concrete execution to the VC DAG on all pairs, with values
     * from memory rather than direct arguments. Exercise nested guards:
     * postconditions after a trap must not evaluate unsafe operations. */
    Function f = {.count=1, .ensures={C(RR,GE,K(0))},
                  .block={{.code={{LOAD, K(0), K(0)}, {LOAD, K(1), K(0)},
                                   {ADD, V(0), V(1)}}, .yes=RETURN(V(2))}}};
    for (Op op = ADD; op <= SLICE; op++) {
        Plan p;
        f.block[0].code[2].op = op;
        CHECK(generate(&f, &p));
        for (unsigned i = 0; i < sizeof table / sizeof *table; i++) {
            for (unsigned j = 0; j < sizeof table / sizeof *table; j++) {
                Input in = {0, 2, table[i], table[j]};
                Witness w;
                Outcome result = replay(&f, in, 256, &w);
                int id = refute(&p, in, 0, 0, NULL);
                if (result == RETURNED) CHECK(id == -1);
                else {
                    CHECK(result == VIOLATION && id >= 0);
                    CHECK(p.vc[id].site.kind == w.site.kind && p.vc[id].site.pc == w.site.pc);
                }
            }
        }
    }
}

static uint64_t now(void) {
    struct timespec ts;
    CHECK(clock_gettime(CLOCK_MONOTONIC, &ts) == 0);
    return (uint64_t)ts.tv_sec * 1000000000 + ts.tv_nsec;
}

static void bench(void) {
    enum { ROUNDS = 10000 };
    Plan p;
    unsigned vcs = 0, hits = 0;
    uint64_t start = now();
    for (int r = 0; r < ROUNDS; r++) {
        for (int i = 0; i < TOTAL; i++) {
            CHECK(generate(&suite[i], &p));
            vcs += p.count;
        }
    }
    uint64_t gen = now() - start;
    start = now();
    for (int r = 0; r < ROUNDS; r++) {
        for (int i = VALID; i < TOTAL; i++) {
            const Function *f = &suite[i];
            Feedback out;
            CHECK(generate(f, &p));
            if (find_bug(f, &p, r+1, &out)) {
                validate(f, &p, out.witness, bugs[i-VALID]);
                hits++;
            }
        }
    }
    uint64_t cex = now() - start;
    CHECK(hits == ROUNDS * BUGS);
    printf("avg_vcgen_us=%.6f\nbug_cex_found_pct=%.2f\navg_cex_ms=%.9f\navg_vcs_per_fn=%.2f\n",
           gen / (1000.0 * ROUNDS * TOTAL), hits * 100.0 / (ROUNDS * BUGS),
           cex / (1000000.0 * hits), vcs / (double)(ROUNDS * TOTAL));
}

int main(int argc, char **argv) {
    if (argc == 1) {
        run_suite();
        edge_cases();
        cross_check_ops();
        puts("PASS: 15 valid, 10 replayed counterexamples, grid and edge cases");
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "bench")) {
        bench();
        return 0;
    }
    for (int i = 0; argc == 2 && i < TOTAL; i++) {
        if (strcmp(argv[1], suite[i].name)) continue;
        Plan p;
        CHECK(generate(&suite[i], &p));
        dump(stdout, &p);
        return 0;
    }
    fprintf(stderr, "usage: %s [bench | function_name]\n", argv[0]);
    return 2;
}
