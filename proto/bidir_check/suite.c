#define _POSIX_C_SOURCE 200809L
#include "check.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define COUNT(a) (sizeof(a) / sizeof *(a))
#define N(op_) ((Node){.op=(op_)})
#define A(op_,x_) ((Node){.op=(op_), .a=(x_)})
#define AB(op_,x_,y_) ((Node){.op=(op_), .a=(x_), .b=(y_)})
#define LET_AS(t) ((Node){.op=LET, .annotation=(t)})
#define NUM(k,x) ((Node){.op=LIT, .a=(k), .number=(x)})
#define RAW(x) NUM(INFER,x)
#define R N(RETURN)
#define G(i) A(GET,i)
#define MUST(c) do { if (!(c)) { \
    fprintf(stderr, "failed: %s at %s:%d\n", #c, __FILE__, __LINE__); exit(1); \
} } while (0)

static const Type point = {STRUCT, 0, 0, 0}, flag = {ENUM, 1, 0, 0};
static const Type slice = {SLICE, U8, 8, 16}, rng = {CAP, RNG, 0, 0};
static const Decl decls[] = {
    {.kind=STRUCT, .count=2, .field={{U8,0,0,255}, {U8,0,0,100}}},
    {.kind=ENUM, .count=3},
    {.kind=STRUCT, .count=2, .field={{U8,0,0,255}, {U8,0,0,100}}},
    {.kind=ENUM, .count=32}
};

static Signature pure(Type t) {
    return (Signature){.result=t, .effects=DECLARED, .work=128};
}

static void param(Signature *s, Type t, Mode mode) {
    MUST(s->arity < PARAMS);
    s->param[s->arity++] = (Param){t, mode};
}

static unsigned passed, negative;

static void run(const char *label, Error want, Signature s, const Node *nodes,
                size_t count, const Function *callee) {
    Function f[2] = {{s, nodes, count}};
    if (callee) f[1] = *callee;
    Module m = {decls, COUNT(decls), f, callee ? 2 : 1};
    Report report = check_module(&m);
    if (report.error != want || (want && report.function)) {
        fprintf(stderr, "%s: expected %d, got %d at fn=%zu node=%zu\n",
                label, want, report.error, report.function, report.node);
        exit(1);
    }
    if (!want) MUST(report.visited == count + (callee ? callee->nodes : 0));
    passed++;
    negative += want != OK;
}

#define CALL_TEST(name,want,s,callee,...) do { \
    Node body_[] = {__VA_ARGS__}; \
    run(name, want, s, body_, COUNT(body_), callee); \
} while (0)
#define TEST(name,want,s,...) CALL_TEST(name,want,s,NULL,__VA_ARGS__)

static void scalars(void) {
    Signature byte = pure(full(U8)), s = byte;
    TEST("return checked downward", OK, s, R, RAW(255));
    TEST("typed left guides right", OK, s, N(LET), N(ADD), NUM(U8,2), RAW(3), R, G(0));
    TEST("ambiguous local", AMBIGUOUS, s, N(LET), RAW(3), R, G(0));
    TEST("no sign conversion", MISMATCH, s, R, NUM(I8,3));
    TEST("no narrowing", MISMATCH, s, R, NUM(U16,3));
    TEST("no implicit widening", MISMATCH, pure(full(U32)), R, NUM(U8,3));
    TEST("negative unsigned", BOUND, s, R, RAW(-1));
    TEST("u8 overflow", BOUND, s, R, N(ADD), RAW(255), RAW(1));
    TEST("u8 underflow", BOUND, s, R, N(SUB), RAW(0), RAW(1));
    TEST("typed operands retain widths", MISMATCH, s, R, N(ADD), RAW(1), NUM(U16,2));
    TEST("refinement on result, not operands", OK, pure(((Type){U8,0,50,50})),
         R, N(ADD), RAW(10), RAW(40));
    TEST("u64 max", OK, pure(full(U64)), R, RAW(UINT64_MAX));
    TEST("u64 product overflow", BOUND, pure(full(U64)), R, N(MUL), RAW(UINT64_MAX), RAW(UINT64_MAX));
    TEST("i64 min", OK, pure(full(I64)), R, RAW(INT64_MIN));
    TEST("i64 min * -1", BOUND, pure(full(I64)), R, N(MUL), RAW(INT64_MIN), RAW(-1));
    s = pure((Type){I16,0,-20,15});
    param(&s, (Type){I16,0,-3,4}, VALUE);
    param(&s, (Type){I16,0,-5,3}, VALUE);
    TEST("four multiplication corners", OK, s, R, N(MUL), G(0), G(1));
    s.result.lo++;
    TEST("corner escapes refinement", BOUND, s, R, N(MUL), G(0), G(1));
    s = pure((Type){U8,0,0,12});
    TEST("retain tighter let interval", OK, s, LET_AS(full(U8)), RAW(11), R, N(ADD), G(0), RAW(1));
    TEST("annotated local mismatch", BOUND, s, LET_AS(s.result), RAW(13), R, RAW(1));
    param(&s, (Type){U8,0,1,12}, VALUE);
    TEST("worst-case upper bound", BOUND, s, R, N(ADD), G(0), RAW(1));
}

static void contracts(void) {
    Signature s = pure(full(U8));
    s.result = (Type){0};
    TEST("no inferred return type", SIGNATURE, s, R, NUM(U8,3));
    s = pure(full(U8));
    s.effects = 0;
    TEST("omitted effect row", SIGNATURE, s, R, RAW(3));
    s.effects = DECLARED;
    s.work = 0;
    TEST("omitted work bound", SIGNATURE, s, R, RAW(3));
    s.work = 1;
    TEST("work exceeded", WORK, s, R, RAW(3));
    s.work = 2;
    TEST("exact work", OK, s, R, RAW(3));
    s.work = UINT64_MAX;
    TEST("recursive call cannot wrap work", WORK, s, R, AB(CALL,0,0));
    param(&s, (Type){0}, VALUE);
    TEST("untyped input", SIGNATURE, s, R, RAW(1));
    s.param[0].type = (Type){U8,0,9,8};
    TEST("inverted interval", SIGNATURE, s, R, RAW(1));
    s.param[0].type = (Type){U8,0,1,256};
    TEST("contract outside base", SIGNATURE, s, R, RAW(1));
    s = pure(full(U8));
    TEST("missing operand", SYNTAX, s, R, N(ADD), RAW(2));
    TEST("trailing expression", SYNTAX, s, R, RAW(0), RAW(1));
    TEST("unknown binding", UNKNOWN, s, R, G(0));
    TEST("unknown function", UNKNOWN, s, R, AB(CALL,1,0));
    Node deep[DEPTH+2];
    deep[0] = R;
    for (unsigned i = 1; i <= DEPTH; i++) deep[i] = N(ADD);
    s.work = 1000;
    run("bounded traversal", LIMIT, s, deep, DEPTH+1, NULL);
}

static void nominal(void) {
    Signature s = pure(point);
    TEST("contextual fields", OK, s, R, A(PACK,2), RAW(200), RAW(100));
    TEST("field bound", BOUND, s, R, A(PACK,2), RAW(0), RAW(101));
    TEST("missing field", ARITY, s, R, A(PACK,1), RAW(0));
    param(&s, (Type){STRUCT,2,0,0}, VALUE);
    TEST("nominal, not structural", MISMATCH, s, R, A(MOVE,0));
    s = pure(full(U8));
    param(&s, point, VALUE);
    TEST("projection", OK, s, R, AB(FIELD,0,1));
    TEST("bad projection", UNKNOWN, s, R, AB(FIELD,0,2));
    TEST("ambiguous record", AMBIGUOUS, s, N(LET), A(PACK,2), RAW(1), RAW(2), R, RAW(0));
    TEST("bad tag", PATTERN, pure(flag), R, A(TAG,3));
    TEST("contextual tag", OK, pure(flag), R, A(TAG,2));
    s = pure((Type){U8,0,1,3});
    param(&s, flag, VALUE);
    s.work = 5; /* RETURN MATCH GET plus max(ARM LIT) */
    TEST("exhaustive out of order", OK, s, R, A(MATCH,3), G(0),
         A(ARM,2), RAW(1), A(ARM,0), RAW(2), A(ARM,1), RAW(3));
    TEST("nonexhaustive", PATTERN, s, R, A(MATCH,2), G(0), A(ARM,0), RAW(1), A(ARM,2), RAW(3));
    TEST("duplicate tag", PATTERN, s, R, A(MATCH,3), G(0),
         A(ARM,0), RAW(1), A(ARM,0), RAW(2), A(ARM,2), RAW(3));
    TEST("wrong arm type", MISMATCH, s, R, A(MATCH,3), G(0),
         A(ARM,0), RAW(1), A(ARM,1), NUM(I8,2), A(ARM,2), RAW(3));
    s.work = 128;
    TEST("synthesized arm join", OK, s, N(LET), A(MATCH,3), G(0),
         A(ARM,0), NUM(U8,1), A(ARM,1), RAW(2), A(ARM,2), RAW(3), R, G(1));
    TEST("join retains last arm", BOUND, s, N(LET), A(MATCH,3), G(0),
         A(ARM,0), NUM(U8,1), A(ARM,1), RAW(2), A(ARM,2), RAW(4), R, G(1));
    s.param[0].type.id = 3;
    Node arms[3+2*VARIANTS];
    arms[0] = R; arms[1] = A(MATCH,VARIANTS); arms[2] = G(0);
    for (unsigned i = 0; i < VARIANTS; i++) {
        arms[3+2*i] = A(ARM,i);
        arms[4+2*i] = RAW(1);
    }
    run("highest enum bit", OK, s, arms, COUNT(arms), NULL);
}

static void loans(void) {
    Signature s = pure(full(U8));
    param(&s, slice, VALUE);
    TEST("last guaranteed index", OK, s, R, A(AT,0), RAW(7));
    TEST("not safe for shortest slice", BOUND, s, R, A(AT,0), RAW(8));
    TEST("index requires usize", MISMATCH, s, R, A(AT,0), NUM(I64,1));
    TEST("move transfers ownership", OK, s, N(LET), A(MOVE,0), R, A(AT,1), RAW(0));
    TEST("implicit copy", NEED_MOVE, s, N(LET), G(0), R, RAW(1));
    TEST("after move", MOVED, s, N(LET), A(MOVE,0), R, A(AT,0), RAW(0));
    TEST("shared aliases", OK, s, A(BORROW,0), A(BORROW,0), A(END_LOAN,1), R, A(AT,2), RAW(0));
    TEST("loan expired", MOVED, s, A(BORROW,0), A(END_LOAN,1), R, A(AT,1), RAW(0));
    TEST("remaining alias", ALIAS, s, A(BORROW,0), A(BORROW,0), A(END_LOAN,1),
         N(LET), A(MOVE,0), R, RAW(0));
    TEST("move loan", ALIAS, s, A(BORROW,0), N(LET), A(MOVE,1), R, RAW(0));
    TEST("shared then unique", ALIAS, s, A(BORROW,0), A(BORROW_MUT,0), R, RAW(1));
    TEST("unique then shared", ALIAS, s, A(BORROW_MUT,0), A(BORROW,0), R, RAW(1));
    TEST("owner frozen", ALIAS, s, A(BORROW_MUT,0), R, A(AT,0), RAW(0));
    TEST("write through shared", ALIAS, s, A(BORROW,0), A(STORE,1), RAW(0), RAW(1), R, RAW(1));
    TEST("exclusive write", OK, s, A(BORROW_MUT,0), A(STORE,1), RAW(7), RAW(1),
         A(END_LOAN,1), R, A(AT,0), RAW(7));
    TEST("write past bound", BOUND, s, A(BORROW_MUT,0), A(STORE,1), RAW(8), RAW(1), R, RAW(1));
    s.result = (Type){U64,0,8,16};
    TEST("length range", OK, s, R, A(LENGTH,0));
    s.result = slice;
    param(&s, flag, VALUE);
    TEST("arm cannot consume owner", ALIAS, s, R, A(MATCH,3), G(1),
         A(ARM,0), A(MOVE,0), A(ARM,1), A(MOVE,0), A(ARM,2), A(MOVE,0));
}

static void calls(void) {
    Signature s = pure(full(U8));
    s.effects |= RNG;
    TEST("effect needs explicit cap", CAPABILITY, s, R, A(RANDOM_BYTE,0));
    param(&s, rng, VALUE);
    TEST("authorized host call", OK, s, R, A(RANDOM_BYTE,0));
    TEST("cap cannot be copied", CAPABILITY, s, N(LET), G(0), R, RAW(0));
    TEST("wrong host slot", UNKNOWN, s, R, A(RANDOM_BYTE,1));
    Node random[] = {R, A(RANDOM_BYTE,0)};
    Function callee = {s, random, COUNT(random)};
    callee.sig.work = 2;
    s.work = 5;
    CALL_TEST("forward effect call", OK, s, &callee, R, AB(CALL,1,1), A(PASS,0));
    CALL_TEST("cannot forge cap", CAPABILITY, s, &callee, R, AB(CALL,1,1), RAW(0));
    CALL_TEST("missing arg", ARITY, s, &callee, R, AB(CALL,1,0));
    s.work = 4;
    CALL_TEST("composition over budget", WORK, s, &callee, R, AB(CALL,1,1), A(PASS,0));
    s.work = 128;
    s.effects = DECLARED;
    TEST("undeclared host effect", EFFECT, s, R, A(RANDOM_BYTE,0));
    CALL_TEST("effect leaks from callee", EFFECT, s, &callee, R, AB(CALL,1,1), A(PASS,0));
    s.effects |= RNG | CLOCK;
    param(&s, (Type){CAP,CLOCK,0,0}, VALUE);
    CALL_TEST("wrong explicit cap", CAPABILITY, s, &callee, R, AB(CALL,1,1), A(PASS,1));
    s.result = full(U64);
    TEST("clock needs clock cap", CAPABILITY, s, R, A(READ_CLOCK,0));
    TEST("clock available", OK, s, R, A(READ_CLOCK,1));
    Node read[] = {R, A(AT,0), RAW(0)};
    callee = (Function){pure(full(U8)), read, COUNT(read)};
    callee.sig.work = 3;
    param(&callee.sig, slice, UNIQUE);
    param(&callee.sig, slice, UNIQUE);
    s = pure(full(U8));
    param(&s, slice, VALUE);
    param(&s, slice, VALUE);
    CALL_TEST("aliased unique arguments", ALIAS, s, &callee, A(BORROW_MUT,0),
              R, AB(CALL,1,2), A(PASS,2), A(PASS,2));
    CALL_TEST("independent unique arguments", OK, s, &callee, A(BORROW_MUT,0), A(BORROW_MUT,1),
              R, AB(CALL,1,2), A(PASS,2), A(PASS,3));
    callee.sig.param[1] = (Param){full(U8), VALUE};
    CALL_TEST("read during unique pass", ALIAS, s, &callee, A(BORROW_MUT,0),
              R, AB(CALL,1,2), A(PASS,2), A(AT,2), RAW(0));
    callee.sig.param[0].mode = SHARED;
    callee.sig.param[0].type.lo = 9;
    CALL_TEST("callee wants longer slice", BOUND, s, &callee, A(BORROW,0),
              R, AB(CALL,1,2), A(PASS,2), RAW(0));
    Node index[] = {R, RAW(1)};
    callee = (Function){pure((Type){U64,0,1,1}), index, COUNT(index)};
    callee.sig.work = 2;
    param(&callee.sig, slice, VALUE);
    CALL_TEST("owner moved by index", MOVED, s, &callee,
              R, A(AT,0), AB(CALL,1,1), A(MOVE,0));
}

static void tests(void) {
    scalars();
    contracts();
    nominal();
    loans();
    calls();
    Decl bad = {.kind=ENUM, .count=VARIANTS+1};
    Module m = {&bad, 1, NULL, 0};
    MUST(check_module(&m).error == BAD_DECL);
    bad = (Decl){.kind=STRUCT, .count=1, .field={rng}};
    MUST(check_module(&m).error == BAD_DECL);
    passed += 2;
    negative += 2;
    MUST(passed >= 40 && negative && negative < passed);
    printf("tests_passed=%u\nnegative_rejected=%u\n", passed, negative);
}

/* 20 logical source lines per function: header, 18 statements and return.
 * Each line below materializes an independent prefix subtree; indexes denote
 * absolute local slots. Build the complete AST outside the timed region. */
enum { FUNCTIONS = 2500, PER_FN = 64, SAMPLES = 31 };
static Function synthetic(unsigned i, Node *ast) {
    Signature s = pure(full(U8));
    s.effects |= RNG;
    s.work = i ? 128 : 64;
    param(&s, (Type){U8,0,0,31}, VALUE);
    param(&s, flag, VALUE);
    param(&s, slice, VALUE);
    param(&s, rng, VALUE);
    size_t count = 0;
    unsigned k = i % 8;
#define LINE(...) do { \
    Node row_[] = {__VA_ARGS__}; \
    MUST(count + COUNT(row_) <= PER_FN); \
    memcpy(ast + count, row_, sizeof row_); count += COUNT(row_); \
} while (0)
    LINE(N(LET), N(MUL), G(0), RAW(2));                                     /* 4 */
    LINE(LET_AS(((Type){U8,0,0,69})), N(ADD), G(4), RAW(k));                /* 5 */
    LINE(A(BORROW,2));                                                       /* 6 */
    LINE(LET_AS(((Type){U64,0,8,16})), A(LENGTH,6));                         /* 7 */
    LINE(N(LET), A(AT,6), RAW(k));                                           /* 8 */
    LINE(A(END_LOAN,6));
    LINE(A(BORROW_MUT,2));                                                   /* 9 */
    LINE(A(STORE,9), RAW(k), G(5));
    LINE(A(END_LOAN,9));
    LINE(LET_AS(point), A(PACK,2), G(8), G(5));                              /* 10 */
    LINE(N(LET), AB(FIELD,10,1));                                            /* 11 */
    LINE(LET_AS(flag), A(TAG,i%3));                                          /* 12 */
    LINE(N(LET), A(MATCH,3), G(1), A(ARM,0), G(5), A(ARM,1), G(11), A(ARM,2), G(0));
    LINE(N(LET), A(RANDOM_BYTE,3));                                          /* 14 */
    LINE(N(LET), A(MOVE,10));                                                /* 15 */
    LINE(N(LET), A(MOVE,2));                                                 /* 16 */
    if (i) LINE(N(LET), AB(CALL,0,4), G(0), G(12), A(MOVE,16), A(PASS,3));  /* 17 */
    else LINE(N(LET), A(AT,16), RAW(k));
    LINE(LET_AS(full(U8)), A(MATCH,3), G(12), A(ARM,0), G(17), A(ARM,1), G(14), A(ARM,2), G(13));
    LINE(R, G(18));
#undef LINE
    return (Function){s, ast, count};
}

static uint64_t now(void) {
    struct timespec ts;
    MUST(clock_gettime(CLOCK_MONOTONIC, &ts) == 0);
    return (uint64_t)ts.tv_sec * 1000000000 + ts.tv_nsec;
}

static int compare(const void *x, const void *y) {
    uint64_t a = *(const uint64_t *)x, b = *(const uint64_t *)y;
    return (a > b) - (a < b);
}

static void bench(void) {
    Function *f = malloc(FUNCTIONS * sizeof *f);
    Node *ast = malloc(FUNCTIONS * PER_FN * sizeof *ast);
    MUST(f && ast);
    size_t total = 0;
    for (unsigned i = 0; i < FUNCTIONS; i++) {
        f[i] = synthetic(i, ast + total);
        total += f[i].nodes;
    }
    Module m = {decls, COUNT(decls), f, FUNCTIONS};
    uint64_t ns[SAMPLES];
    for (unsigned i = 0; i < SAMPLES; i++) {
        uint64_t start = now();
        Report r = check_module(&m);
        ns[i] = now() - start;
        if (r.error) fprintf(stderr, "error=%d fn=%zu node=%zu\n", r.error, r.function, r.node);
        MUST(!r.error && r.lines == 50000 && r.visited == total);
    }
    qsort(ns, SAMPLES, sizeof *ns, compare);
    double ms = ns[SAMPLES / 2] / 1e6;
    printf("functions=%d lines=50000 visited=%zu samples=%d\n", FUNCTIONS, total, SAMPLES);
    printf("check_kloc_per_sec=%.3f\ncheck_50kloc_ms=%.6f\n", 50000.0 / ms, ms);
    free(ast);
    free(f);
}

int main(int argc, char **argv) {
    tests();
    if (argc == 2 && !strcmp(argv[1], "bench")) bench();
    else if (argc != 1) return 2;
    return 0;
}
