#include "firstbloom.h"

uint64_t firstbloom_sample(uint64_t h, unsigned seed, unsigned n, unsigned width) {
    check(seed < 64 && n && n <= 33 && width && width <= 5, "bouquet limits");
    unsigned day[33], earliest[34][34] = {{0}};
    for (unsigned i = 0; i < n; ++i) {
        day[i] = 1 + (seed*9 + 7*i + (i + seed)*(3*i + 5)%71)%32;
        h = fold(h, day[i]);
    }
    /* Skip the last flower or include the whole block ending there. */
    for (unsigned count = 1; count*width <= n; ++count) {
        for (unsigned end = count*width; end <= n; ++end) {
            unsigned ready = earliest[count - 1][end - width];
            for (unsigned j = end - width; j < end; ++j)
                if (day[j] > ready) ready = day[j];
            if (end > count*width && earliest[count][end - 1] < ready)
                ready = earliest[count][end - 1];
            earliest[count][end] = ready;
        }
        unsigned flowers = 0;
        for (unsigned j = 0; j < n; ++j) flowers += day[j] <= earliest[count][n];
        h = fold(fold(h, earliest[count][n]), flowers);
    }
    return h;
}
