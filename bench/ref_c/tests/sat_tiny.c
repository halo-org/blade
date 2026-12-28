#include "../sat_tiny.c"
#include "cases.h"

_Static_assert(sizeof(int) == 4 && sizeof(clause) == 12, "three i32 literals");

static void exercise(clause *f, int n, int possible) {
    for (int j = n; j < clauses; ++j) f[j] = f[j % n];
    feed(f, clauses * sizeof *f);
    int verdict = solve(&states[0], f);
    check(verdict == possible, "SAT vs enumeration");
    observe(&verdict, sizeof verdict);
    if (verdict) {
        for (int j = 0; j < clauses; ++j)
            check(satisfied(states[0].value, f[j]), "SAT witness");
        observe(states[0].value, sizeof states[0].value);
    }
}

int main(int argc, char **argv) {
    begin_cases(argc, argv);
    uint64_t seed = 7;
    clause *f = formulas[0];
    /* Differential test: enumerate all assignments on six variables. */
    for (int t = 0; t < 64; ++t) {
        int n = 12 + t % 32;
        for (int j = 0; j < n; ++j) {
            int *v = f[j].lit;
            do {
                for (int i = 0; i < 3; ++i) v[i] = random64(&seed) % 12;
            } while (v[0] / 2 == v[1] / 2 || v[0] / 2 == v[2] / 2 || v[1] / 2 == v[2] / 2);
        }
        int possible = 0;
        for (int m = 0; m < 64; ++m) {
            int v[6];
            for (int i = 0; i < 6; ++i) v[i] = (m >> i) & 1;
            int match = 1;
            for (int j = 0; j < n; ++j) match &= satisfied(v, f[j]);
            possible |= match;
        }
        exercise(f, n, possible);
    }
    /* Forbid seven assignments on the last three variables, then all
       eight on the first three. Reuse the solver across verdicts. */
    for (int omitted = 0; omitted <= 8; ++omitted) {
        int n = 0, base = omitted == 8 ? 0 : variables - 3;
        for (int mask = 0; mask < 8; ++mask) {
            if (mask == omitted) continue;
            for (int i = 0; i < 3; ++i) f[n].lit[i] = 2 * (base + i) + ((mask >> i) & 1);
            ++n;
        }
        exercise(f, n, omitted != 8);
    }
    finish_cases();
}
