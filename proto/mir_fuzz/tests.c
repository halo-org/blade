#include "mir.h"

#include <string.h>

/* Explicit example includes both sides of the merge and loop-carried
   stores. A value from a non-taken branch must never be observed. */
static Program example(void)
{
    return (Program){.count = 2, .fn = {
        {.end = 14, .rows = {
            [2] = {ULT, 0, 1, 0}, {IF, 2, 0, 0},
            {ADD, 0, 1, 0}, {ELSE, 0, 0, 0}, {SUB, 0, 1, 0},
            {PHI, 4, 6, 0}, {LOOP, 7, 0, 3}, {CALL, 8, 1, 1},
            {MASK, 9, 0, WORDS - 1}, {STORE, 10, 9, 0},
            {NEXT, 9, 0, 0}, {RET, 12, 0, 0}
        }},
        {.end = 4, .rows = {[2] = {ADD, 0, 1, 0}, {RET, 2, 0, 0}}}
    }};
}

static void control(void)
{
    Program p = example();
    CHECK(valid(&p) && size(&p) == 14);
    for (unsigned i = 0; i < 2; ++i) {
        Input in = {.a = i ? 200 : 1, .b = 42};
        Word v = i ? 158 : 43;
        Output ref = interpret(&p, &in);
        Output out = execute(&p, &in, CORRECT);
        CHECK(!differs(&ref, &out));
        for (unsigned n = 0; n < 3; ++n) {
            v += in.b;
            CHECK(out.mem[v % WORDS] == v);
        }
        CHECK(v == out.result);
    }
    Input in = {.a = UINT64_MAX, .b = 42};
    Output ref = interpret(&p, &in), out = execute(&p, &in, CORRECT);
    CHECK(!differs(&ref, &out) && ref.result == 83);
}

static void rejection(void)
{
    Program p;
#define INVALID(edit) do { p = example(); edit; CHECK(!valid(&p)); } while (0)
    INVALID(p.count = 0);
    INVALID(p.fn[0].end = REGISTERS + 1);
    INVALID(p.fn[0].rows[2].a = 2);           /* self-use */
    INVALID(p.fn[0].rows[6].b = 4);           /* other arm */
    INVALID(p.fn[0].rows[7].b = 4);           /* swapped phi input */
    INVALID(p.fn[0].rows[7].op = ELSE);
    INVALID(p.fn[0].rows[8].imm = 0);
    INVALID(p.fn[0].rows[8].imm = MAX_TRIPS + 1);
    INVALID(p.fn[0].rows[9].imm = 0);         /* recursion */
    INVALID(p.fn[0].rows[9].imm = 2);         /* no callee */
    INVALID(p.fn[0].rows[10].imm = WORDS);    /* mask cannot prove bound */
    INVALID(p.fn[0].rows[11].a = 1);          /* raw input as index */
    INVALID(p.fn[0].rows[12].a = 11);         /* store has no result */
    INVALID(p.fn[0].rows[13].a = 9);          /* loop-local escape */
    INVALID(p.fn[0].rows[13].op = OPS);
    INVALID(p.fn[1].rows[2].op = RET);
#undef INVALID
    /* Structurally finite but outside the verifier's work budget. */
    p = (Program){.count = 1};
    Function *f = p.fn;
    for (Id i = 2; i < 8; ++i) f->rows[i] = (Row){LOOP, 0, 0, MAX_TRIPS};
    for (Id i = 8; i < 14; ++i) f->rows[i] = (Row){NEXT, 0, 0, 0};
    f->rows[14] = (Row){RET, 13, 0, 0};
    f->end = 15;
    CHECK(!valid(&p));
    for (Id i = 2; i < 8; ++i) f->rows[i].imm = 1;
    CHECK(valid(&p));
}

static void deterministic(void)
{
    Program a = {0}, b = {0};
    Input x, y;
    generate(UINT64_MAX, &a, &x);
    generate(123, &b, &y);
    generate(UINT64_MAX, &b, &y);
    CHECK(valid(&a) && valid(&b));
    CHECK(a.count == b.count && !memcmp(&x, &y, sizeof x));
    bool seen[OPS] = {0};
    for (unsigned i = 0; i < a.count; ++i) {
        CHECK(a.fn[i].end == b.fn[i].end);
        for (Id j = 2; j < a.fn[i].end; ++j) {
            Row r = a.fn[i].rows[j], s = b.fn[i].rows[j];
            CHECK(r.op == s.op && r.a == s.a && r.b == s.b && r.imm == s.imm);
            seen[r.op] = true;
        }
    }
    for (Op op = 0; op < OPS; ++op) CHECK(seen[op]);
}

static void regression(void)
{
    /* Requires exposing a value from a particular nested branch iteration. */
    Program p = {0};
    Input in;
    generate(1141, &p, &in);
    CHECK(valid(&p));
    shrink(&p, &in, SIGNED_LT);
    unsigned n = size(&p);
    CHECK(n <= 4);
    shrink(&p, &in, SIGNED_LT);
    CHECK(size(&p) == n);
}

int main(void)
{
    control();
    rejection();
    deterministic();
    regression();
    puts("MIR validation, execution, replay and shrink regressions passed");
}
