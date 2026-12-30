#include "elbows.h"

uint64_t elbows_sample(uint64_t h, unsigned seed, unsigned n, unsigned density) {
    check(seed < 64 && n && n <= 9 && density <= 13, "elbow limits");
    unsigned occupied[81], points[81], count[81] = {0}, used = 0;
    for (unsigned i = 0; i < n*n; ++i) {
        unsigned x = 13*seed + 3*i + (5*i*i + 11*seed*i)%109;
        occupied[i] = x%13 < density;
        if (occupied[i]) points[used++] = i;
        h = fold(h, occupied[i]);
    }

    /* Each ordered diagonal picks the corner on the first point's row
       and the second point's column. The reverse order picks the other. */
    unsigned total = 0;
    for (unsigned i = 0; i < used; ++i) {
        for (unsigned j = 0; j < used; ++j) {
            unsigned corner = points[i]/n*n + points[j]%n;
            if (corner != points[i] && corner != points[j] && occupied[corner]) {
                ++count[corner];
                ++total;
            }
        }
    }
    for (unsigned i = 0; i < n*n; ++i) h = fold(h, count[i]);
    return fold(h, total);
}
