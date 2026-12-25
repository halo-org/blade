#define _POSIX_C_SOURCE 200809L
#include "mir.h"
#include <string.h>
#include <time.h>

enum { N = 100000, TRIALS = 15, DESIGNS = 3 };
static const Design *const designs[DESIGNS] = { &cfg, &anf, &sea };
static const uint32_t table[] = { 7, 3, 9, 5, 17, 1, 8, 2, 4, 11, 0, 6, 22, 10, 12, 13 };

// Reference semantics: execute structured source, skipping untaken arms.
// IF/ELSE/END delimiters are not executable IR and introduce no phis here.
static Result interpret(const Source *s, Input in) {
    uint32_t *r = alloc(s->n + 1, sizeof *r);
    Result result = {0};
    for (Id i = 1; i <= s->n; ++i) {
        Expr e = s->ops[i];
        uint32_t a = e.op == LIT ? e.a : r[e.a], b = r[e.b];
        switch (e.op) {
        case X: r[i] = in.x; break;
        case Y: r[i] = in.y; break;
        case LIT: r[i] = a; break;
        case XOR: r[i] = a ^ b; break;
        case AND: r[i] = a & b; break;
        case ADD:
            if (a + b < a) goto done;
            r[i] = a + b;
            break;
        case LOAD:
            if (a >= in.len) goto done;
            r[i] = in.table[a];
            break;
        case IF: case ELSE: {
            if (e.op == IF && a) break;
            Id nesting = 0;
            while (++i <= s->n) {
                Op op = s->ops[i].op;
                if (op == IF) ++nesting;
                if (op == ELSE && !nesting && e.op == IF) break;
                if (op == END) {
                    if (!nesting) break;
                    --nesting;
                }
            }
            if (e.op == ELSE) r[i] = a;
            break;
        }
        case END: r[i] = a; break;
        case RET: result = (Result){true, a}; goto done;
        default: abort();
        }
    }
    abort();
done:
    free(r);
    return result;
}

static Id put(Source *s, Op op, Id a, Id b) {
    CHECK(s->n < N);
    if (op == IF) ++s->diamonds;
    s->ops[++s->n] = (Expr){ op, a, b };
    return s->n;
}

static Source start(void) {
    Source s = { .ops = alloc(N + 1, sizeof(Expr)) };
    put(&s, X, 0, 0);
    put(&s, Y, 0, 0);
    return s;
}

static Source example(void) {
    Source s = start();
    Id x = 1, y = 2;
    Id first = put(&s, XOR, x, y);
    Id dup = put(&s, XOR, y, x);
    put(&s, AND, first, dup); // dead total operation
    put(&s, IF, x, 0);
    put(&s, ADD, x, y);     // unused but may trap
    Id a = put(&s, XOR, y, x);
    put(&s, ELSE, a, 0);
    Id b = put(&s, LOAD, y, 0);
    Id c = put(&s, END, b, 0);
    put(&s, RET, c, 0);
    return s;
}

static uint32_t random_word(uint32_t *seed) {
    *seed = *seed * 1664525u + 1013904223u;
    return *seed;
}

static Id tree(Source *s, Id a, Id b, uint32_t *seed, int depth) {
    uint32_t choice = random_word(seed) >> 8;
    Id k = put(s, LIT, choice & 15, 0);
    Id t = put(s, AND, a, k);
    if (depth && choice % 3) {
        put(s, IF, t, 0);
        Id yes = tree(s, b, t, seed, depth - 1);
        put(s, ELSE, yes, 0);
        Id no = tree(s, a, b, seed, depth - 1);
        Id result = put(s, END, no, 0);
        return put(s, XOR, result, a);
    }
    if (choice & 256) put(s, ADD, a, b);
    switch ((choice >> 3) % 5) {
    case 0: return put(s, LOAD, a, 0);
    case 1: return put(s, ADD, a, b);
    case 2: return put(s, XOR, a, b);
    case 3: return put(s, LOAD, t, 0);
    default: return a;
    }
}

// The timed unit is one input row, including control delimiters and RET.
// Equal source workload, not equal arena size, for all three designs.
static Source corpus(void) {
    Source s = start();
    uint32_t seed = 123456;
    Id mask = put(&s, LIT, 15, 0);
    Id bit = put(&s, LIT, 1, 0);
    Id acc = 1;
    while (s.n + 25 < N) {
        Id k = put(&s, LIT, random_word(&seed), 0);
        Id data = put(&s, XOR, acc, k);
        Id dup = put(&s, XOR, k, acc);
        Id test = put(&s, AND, data, bit);
        Id index = put(&s, AND, dup, mask);
        put(&s, IF, test, 0);
        Id a = put(&s, LOAD, index, 0);
        Id shared = put(&s, XOR, k, acc);
        Id yes = put(&s, XOR, shared, a);
        put(&s, XOR, a, 2);
        put(&s, ELSE, yes, 0);
        Id nested = put(&s, AND, index, 2);
        put(&s, IF, nested, 0);
        Id sum = put(&s, ADD, index, bit);
        Id sum2 = put(&s, ADD, bit, index);
        Id mix = put(&s, XOR, sum, sum2);
        put(&s, ELSE, mix, 0);
        Id b = put(&s, LOAD, index, 0);
        Id no = put(&s, END, b, 0);
        Id value = put(&s, END, no, 0);
        Id merged = put(&s, XOR, value, data);
        Id dead = put(&s, XOR, index, merged);
        put(&s, AND, dead, k);
        Id turn = put(&s, AND, merged, mask);
        acc = put(&s, XOR, merged, turn);
    }
    while (s.n + 1 < N) acc = put(&s, XOR, acc, 2);
    put(&s, RET, acc, 0);
    return s;
}

static Ir reload(const Design *d, Ir ir) {
    FILE *f = tmpfile();
    CHECK(f);
    dump_ir(f, d, ir);
    rewind(f);
    Ir parsed = read_ir(f, d);
    CHECK(!fclose(f));
    CHECK(ir.n == parsed.n && !memcmp(ir.rows, parsed.rows, (ir.n + 1) * d->width));
    free(ir.rows);
    return parsed;
}

static bool same(Result a, Result b) {
    return a.ok == b.ok && (!a.ok || a.out == b.out);
}

static Id removed(const Design *d, Ir ir) {
    Id n = 0;
    for (Id i = 1; i <= ir.n; ++i) {
        const Expr *e = (const Expr *)((const char *)ir.rows + i * d->width);
        if (e->op == DEAD) ++n;
    }
    return n;
}

static size_t programs, cases;

static void check(const Source *s, const Input *inputs, size_t n, bool small) {
    Result *expected = alloc(n, sizeof(Result));
    for (size_t j = 0; j < n; ++j) expected[j] = interpret(s, inputs[j]);
    for (size_t k = 0; k < DESIGNS; ++k) {
        const Design *d = designs[k];
        Ir ir = d->build(s);
        for (int optimized = 0; optimized < 2; ++optimized) {
            if (optimized) d->optimize(ir);
            ir = reload(d, ir);
            Vc v = d->vcgen(ir);
            Code m = d->lower(ir);
            for (size_t j = 0; j < n; ++j) {
                Result target = execute(&m, inputs[j]);
                Result proof_result = evaluate(&v, inputs[j]);
                if (!same(expected[j], target) || !same(expected[j], proof_result)) {
                    fprintf(stderr, "%s opt=%d input=%zu expected=%d:%u target=%d:%u vc=%d:%u\n",
                            d->name, optimized, j, expected[j].ok, expected[j].out,
                            target.ok, target.out, proof_result.ok, proof_result.out);
                    abort();
                }
            }
            if (small) {
                CHECK(v.count == 2 && removed(d, ir) == (optimized ? 3u : 0u));
                // Negative controls: force the false arm and unguard the load VC.
                Input in = {1, 30, 16, table};
                Result good = interpret(s, in);
                CHECK(good.ok && good.out == 31);
                for (Id i = 0; i < m.len; ++i) {
                    if (m.ins[i].op == JZ) m.ins[i].op = JMP;
                }
                CHECK(!same(good, execute(&m, in)));
                v.checks[1].path = 0;
                CHECK(!same(good, evaluate(&v, in)));
            }
            free_vc(&v);
            free_code(&m);
        }
        free(ir.rows);
    }
    free(expected);
    ++programs;
    cases += n;
}

static void test(const Source *big) {
    Input inputs[400];
    size_t n = 0;
    for (uint32_t x = 0; x < 20; ++x) {
        for (uint32_t y = 0; y < 20; ++y) {
            uint32_t a = x < 18 ? x : UINT32_MAX - (x & 1);
            uint32_t b = y < 18 ? y : UINT32_MAX - (y & 1);
            inputs[n++] = (Input){a, b, 16, table};
        }
    }
    Source s = example();
    CHECK(!interpret(&s, (Input){UINT32_MAX, 1, 16, table}).ok);
    CHECK(!interpret(&s, (Input){0, 16, 16, table}).ok);
    CHECK(interpret(&s, (Input){0, 15, 16, table}).out == 13);
    check(&s, inputs, n, true);
    free(s.ops);
    // An unused load in the true arm must neither disappear nor trap in
    // the empty false arm. A join must not reuse a non-dominating value.
    s = start();
    put(&s, IF, 1, 0);
    put(&s, LOAD, 2, 0);
    Id t = put(&s, XOR, 1, 2);
    put(&s, ELSE, t, 0);
    Id join = put(&s, END, 2, 0);
    Id post = put(&s, XOR, 1, 2);
    Id answer = put(&s, XOR, post, join);
    put(&s, RET, answer, 0);
    CHECK(interpret(&s, (Input){0, 17, 16, table}).ok);
    CHECK(!interpret(&s, (Input){1, 17, 16, table}).ok);
    check(&s, inputs, n, false);
    free(s.ops);
    uint32_t seed = 314159;
    for (int run = 0; run < 100; ++run) {
        s = start();
        Id value = tree(&s, 1, 2, &seed, 5);
        put(&s, RET, value, 0);
        check(&s, inputs, n, false);
        free(s.ops);
    }
    Input full[] = { {0, 0, 16, table}, {1, 7, 16, table}, {77, 32, 0, NULL},
                     {UINT32_MAX, UINT32_MAX, 16, table} };
    CHECK(big->n == N);
    check(big, full, sizeof full / sizeof *full, false);
    fprintf(stderr, "PASS: %d designs x 2 stages, %zu text roundtrips and "
                    "%zu source/VC/target cases each\n", DESIGNS, programs, cases);
}

static double micros(void) {
    struct timespec t;
    CHECK(!clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t));
    return t.tv_sec * 1e6 + t.tv_nsec / 1000.0;
}

static int compare(const void *a, const void *b) {
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

static void bench(const Source *s) {
    double us[DESIGNS][TRIALS];
    size_t bytes[DESIGNS];
    Id dead[DESIGNS], ins[DESIGNS], vcs[DESIGNS];
    // Warm up once. Time allocations, GVN and DCE together on fresh IRs;
    // construction, result checks, VC generation and lowering are untimed.
    for (int t = 0; t <= TRIALS; ++t) {
        for (int j = 0; j < DESIGNS; ++j) {
            int k = (j + t) % DESIGNS;
            const Design *d = designs[k];
            Ir ir = d->build(s);
            bytes[k] = sizeof(Ir) + (ir.n + 1) * d->width;
            double start = micros();
            d->optimize(ir);
            double elapsed = micros() - start;
            Id count = removed(d, ir);
            if (t) {
                CHECK(count == dead[k]);
                us[k][t - 1] = elapsed;
            } else {
                CHECK(count > 0);
                dead[k] = count;
                Vc v = d->vcgen(ir);
                Code m = d->lower(ir);
                ins[k] = m.len;
                vcs[k] = v.count;
                if (k) CHECK(count == dead[0] && v.count == vcs[0]);
                free_vc(&v);
                free_code(&m);
            }
            free(ir.rows);
        }
    }
    puts("ir,ir_bytes_100k,bytes_per_inst,opt_pass_us_100k,removed,checks,pseudo_x86_rows,roundtrip_pass");
    for (int k = 0; k < DESIGNS; ++k) {
        qsort(us[k], TRIALS, sizeof(double), compare);
        printf("%s,%zu,%.5f,%.3f,%u,%u,%u,1\n", designs[k]->name, bytes[k],
               (double)bytes[k] / s->n, us[k][TRIALS / 2], dead[k], vcs[k], ins[k]);
    }
}

static void dump(void) {
    Source s = example();
    for (int k = 0; k < DESIGNS; ++k) {
        const Design *d = designs[k];
        Ir ir = d->build(&s);
        dump_ir(stdout, d, ir);
        d->optimize(ir);
        dump_ir(stdout, d, ir);
        Vc v = d->vcgen(ir);
        Code m = d->lower(ir);
        dump_vc(&v);
        dump_code(&m);
        free_vc(&v);
        free_code(&m);
        free(ir.rows);
    }
    free(s.ops);
}

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "dump")) dump();
    else if (argc == 1 || (argc == 2 && !strcmp(argv[1], "bench"))) {
        Source big = corpus();
        test(&big);
        if (argc == 2) bench(&big);
        free(big.ops);
    } else {
        fprintf(stderr, "usage: %s [bench|dump]\n", argv[0]);
        return 2;
    }
    return 0;
}
