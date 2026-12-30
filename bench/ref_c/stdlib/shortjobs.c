#include "shortjobs.h"

uint64_t shortjobs_sample(uint64_t h, unsigned seed, unsigned n, unsigned spread) {
    check(seed < 64 && n && n <= 33 && spread && spread <= 127, "job limits");
    unsigned starts[33], lengths[33], order[33];
    for (unsigned i = 0; i < n; ++i) {
        starts[i] = (11*seed + 17*i + (13*i*i + 5*seed*i + 2)%101)%spread;
        lengths[i] = 1 + (3*seed + 7*i + (seed*i + i*i)%29)%9;
        h = fold(fold(h, starts[i]), lengths[i]);
        unsigned j = i;
        while (j && lengths[order[j - 1]] > lengths[i]) {
            order[j] = order[j - 1];
            --j;
        }
        order[j] = i;
    }
    /* The first available job in stable duration order wins each dispatch. */
    unsigned time = 0, wait = 0;
    for (unsigned left = n; left; --left) {
        unsigned j = 0;
        while (starts[order[j]] > time) {
            if (++j == left) { ++time; j = 0; }
        }
        unsigned id = order[j];
        wait += time - starts[id];
        time += lengths[id];
        h = fold(fold(h, id), time);
        for (unsigned k = j + 1; k < left; ++k) order[k - 1] = order[k];
    }
    return fold(h, wait);
}
