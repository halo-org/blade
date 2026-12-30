#include "endpicks.h"

/* Evaluate each play by the margin for the player about to pick. */
static int margin(const int *row, unsigned n, unsigned *choices) {
    if (n == 1) {
        *choices = 1;
        return *row;
    }
    int left = row[0] - margin(row + 1, n - 1, choices);
    int right = row[n - 1] - margin(row, n - 1, choices);
    *choices = left == right ? 2 : 1;
    return left > right ? left : right;
}

uint64_t endpicks_sample(uint64_t h, unsigned seed, unsigned n, unsigned values) {
    check(seed < 64 && n && n <= 15 && values && values <= 32, "end pick limits");
    int row[15], sum = 0;
    for (unsigned i = 0; i < n; ++i) {
        row[i] = 1 + (17*i + 5*seed + (i*i + 7*seed*i + 3)%47)%values;
        h = fold(h, row[i]);
    }
    for (unsigned m = 1; m <= n; ++m) {
        unsigned choices;
        sum += row[m - 1];
        int lead = margin(row, m, &choices);
        h = fold(fold(h, (sum + lead)/2), choices);
    }
    return h;
}
