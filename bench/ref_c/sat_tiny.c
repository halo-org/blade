#include "bench.h"

enum { variables = 200, clauses = 750, instances = 8 };
const struct workload workload = {instances, "instances", UINT64_C(0xffb6a6c13b6e5208)};

/* Literal 2*i requires variable i to be false, 2*i+1 requires true. */
typedef struct { int lit[3]; } clause;
typedef struct {
    int value[variables], bias[variables];
    int trail[variables], used;
    int head[2 * variables], next[clauses * 3];
} solver;
static clause formulas[instances][clauses];
static solver states[instances];
static int sat[instances];

static int satisfied(const int *value, clause c) {
    for (int j = 0; j < 3; ++j) {
        int lit = c.lit[j];
        if (value[lit / 2] == lit % 2) return 1;
    }
    return 0;
}

void prepare(void) {
    uint64_t seed = 5;
    for (int i = 0; i < instances; ++i) {
        int model[variables];
        for (int j = 0; j < variables; ++j) model[j] = random64(&seed) & 1;
        for (int j = 0; j < clauses; ++j) {
            clause c;
            do {
                for (int k = 0; k < 3; ++k) c.lit[k] = random64(&seed) % (2 * variables);
            } while (c.lit[0] / 2 == c.lit[1] / 2 || c.lit[0] / 2 == c.lit[2] / 2 ||
                     c.lit[1] / 2 == c.lit[2] / 2 || !satisfied(model, c));
            formulas[i][j] = c;
        }
        /* Every fourth instance forbids all eight assignments to x0..x2. */
        if (i % 4 == 3) {
            for (int j = 0; j < 8; ++j) {
                for (int k = 0; k < 3; ++k) formulas[i][j].lit[k] = 2 * k + ((j >> k) & 1);
            }
        }
    }
}

static void assign(solver *s, int lit) {
    s->trail[s->used++] = lit;
    s->value[lit / 2] = lit % 2;
}

/* Revisit only clauses that lost a literal since the previous decision. */
static int propagate(solver *s, const clause *f, int cursor) {
    while (cursor < s->used) {
        int lost = s->trail[cursor++] ^ 1;
        for (int k = s->head[lost]; k >= 0; k = s->next[k]) {
            const int *lits = f[k / 3].lit;
            int a = lits[(k + 1) % 3], b = lits[(k + 2) % 3];
            int x = s->value[a / 2], y = s->value[b / 2];
            if (x == a % 2 || y == b % 2) continue;
            if (x < 0 && y < 0) continue;
            if (x >= 0 && y >= 0) return 0;
            assign(s, x < 0 ? a : b);
        }
    }
    return 1;
}

static int search(solver *s, const clause *f, int var) {
    while (var < variables && s->value[var] >= 0) ++var;
    if (var == variables) return 1;
    int saved = s->used;
    for (int sign = 0; sign <= 1; ++sign) {
        assign(s, 2 * var + (sign ^ (s->bias[var] > 0)));
        if (propagate(s, f, saved) && search(s, f, var + 1)) return 1;
        while (s->used > saved) s->value[s->trail[--s->used] / 2] = -1;
    }
    return 0;
}

static int solve(solver *s, const clause *f) {
    s->used = 0;
    memset(s->bias, 0, sizeof s->bias);
    for (int i = 0; i < variables; ++i) s->value[i] = -1;
    for (int i = 0; i < 2 * variables; ++i) s->head[i] = -1;
    for (int k = 0; k < clauses * 3; ++k) {
        int lit = f[k / 3].lit[k % 3];
        s->bias[lit / 2] += lit % 2 ? 1 : -1;
        s->next[k] = s->head[lit];
        s->head[lit] = k;
    }
    return search(s, f, 0);
}

void run(void) {
    for (int i = 0; i < instances; ++i) sat[i] = solve(&states[i], formulas[i]);
}

uint64_t checksum(void) {
    uint64_t h = 0;
    for (int i = 0; i < instances; ++i) {
        check(sat[i] == (i % 4 != 3), "wrong SAT verdict");
        h = fold(h, sat[i]);
        if (!sat[i]) continue;
        int *v = states[i].value;
        for (int j = 0; j < clauses; ++j) check(satisfied(v, formulas[i][j]), "invalid model");
        for (int j = 0; j < variables; ++j) h = fold(h, v[j]);
    }
    return h;
}
