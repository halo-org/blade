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
        check(states[0].used == variables, "incomplete SAT trail");
        observe(states[0].trail, sizeof states[0].trail);
    } else {
        check(!states[0].used, "conflict did not unwind");
        for (int i = 0; i < variables; ++i) check(states[0].value[i] == -1, "stale decision");
    }
    observe(states[0].value, sizeof states[0].value);
}

/* Once x0 and x1 are chosen, every losing pair forces x2. An implication
   chain reaches a contradictory pair at its far end. For winner == 4 all
   four decisions fail. Otherwise the winning pair and an all-zero suffix
   are a witness. Two opposite x1 guards keep every clause ternary. */
static void chain(clause *f, int end, int winner, int rotation) {
    int n = 0;
    for (int pair = 0; pair < 4; ++pair)
        f[n++] = (clause){{1 - pair % 2, 3 - pair / 2, 4 + (pair != winner)}};
    for (int i = 3; i < end; ++i) {
        for (int guard = 2; guard < 4; ++guard)
            f[n++] = (clause){{2 * (i - 1), 2 * i + 1, guard}};
    }
    for (int guard = 2; guard < 4; ++guard)
        f[n++] = (clause){{2 * (end - 2), 2 * (end - 1), guard}};
    for (int i = 0; i < n; ++i) {
        clause c = f[i];
        for (int j = 0; j < 3; ++j) f[i].lit[j] = c.lit[(j + rotation) % 3];
    }
    exercise(f, n, winner < 4);
    if (winner < 4)
        check(states[0].value[0] + 2 * states[0].value[1] == winner, "SAT decision pair");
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
    const int widths[] = {4, 5, 7, 8, 31, 32, 63, 128, 199, variables};
    for (unsigned i = 0; i < sizeof widths / sizeof *widths; ++i)
        for (int rotation = 0; rotation < 3; ++rotation)
            for (int winner = 0; winner <= 4; ++winner)
                chain(f, widths[i], winner, rotation);
    finish_cases();
}
