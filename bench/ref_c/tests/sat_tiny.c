#include "../sat_tiny.c"

/* Differential test: enumerate all assignments on six variables. */
int main(void) {
    uint64_t seed = 7;
    clause *f = formulas[0];
    for (int t = 0; t < 64; ++t) {
        int n = 12 + t % 32;
        for (int j = 0; j < n; ++j) {
            int *v = f[j].lit;
            do {
                for (int i = 0; i < 3; ++i) v[i] = random64(&seed) % 12;
            } while (v[0] / 2 == v[1] / 2 || v[0] / 2 == v[2] / 2 || v[1] / 2 == v[2] / 2);
        }
        for (int j = n; j < clauses; ++j) f[j] = f[j % n];
        int possible = 0;
        for (int m = 0; m < 64; ++m) {
            int v[6];
            for (int i = 0; i < 6; ++i) v[i] = (m >> i) & 1;
            int match = 1;
            for (int j = 0; j < n; ++j) match &= satisfied(v, f[j]);
            possible |= match;
        }
        check(solve(&states[0], f) == possible, "SAT vs enumeration");
    }
}
