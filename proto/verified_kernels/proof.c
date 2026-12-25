/* Consumers supply sequents in integer difference logic. Each line ends
   with the goal x-y <= k. Refute its negation and replay the certificate. */
#include "blade.h"
#include <stdio.h>
#include <string.h>

static VC vc;
static Result result;

/* Reusable BV lemma for the three disjoint pivot candidates. Bounds on
   both endpoints exclude overflow in the sum and the precondition lo+2. */
static int midpoint(void) {
    init(&vc);
    Word lo = bits(&vc, 64), hi = bits(&vc, 64), max = literal(64, 1 << 20);
    assume(&vc, ule(&vc, lo, max));
    assume(&vc, ule(&vc, hi, max));
    assume(&vc, ule(&vc, add(&vc, lo, literal(64, 2)), hi));
    Word mid = shift(add(&vc, lo, hi), -1);
    assume(&vc, either(&vc, ule(&vc, mid, lo), ule(&vc, hi, mid)));
    solve(&vc, &result);
    return result.verdict != UNSAT || !check(&vc, &result);
}

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "midpoint")) return midpoint();
    if (argc != 1) return 2;
    int count, cases = 0;
    while (scanf("%d", &count) == 1) {
        if (count < 1 || count > H) return 2;
        init(&vc);
        for (int i = 0; i < count; i++) {
            int x, y, k;
            if (scanf("%d%d%d", &x, &y, &k) != 3 || x < 0 || y < 0 || x >= Z || y >= Z)
                return 2;
            while (vc.nz <= x || vc.nz <= y) integer(&vc);
            int fact = le(&vc, x, y, k);
            assume(&vc, i + 1 == count ? -fact : fact);
        }
        solve(&vc, &result);
        if (result.verdict != UNSAT || !check(&vc, &result)) {
            fprintf(stderr, "unproved VC %d, solver verdict %d\n", cases + 1, result.verdict);
            return 1;
        }
        cases++;
    }
    if (!feof(stdin) || !cases) return 2;
    printf("replayed_vcs=%d\n", cases);
    return 0;
}
