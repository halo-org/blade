#include "ticketmoves.h"

/* Each insertion shifts one ticket per inversion. Equal priorities
   never pass one another. */
uint64_t ticketmoves_sample(uint64_t h, unsigned seed, unsigned n, unsigned kinds) {
    struct ticket { unsigned priority, index; } jobs[64];
    unsigned inversions = 0, gain = 0;
    check(n <= 64 && kinds, "ticket count and priority classes");
    for (unsigned i = 0; i < n; ++i) {
        unsigned priority = (seed*11 + i*29 + i/3) % kinds;
        unsigned j = i;
        while (j && jobs[j-1].priority > priority) {
            jobs[j] = jobs[j-1];
            --j;
        }
        jobs[j] = (struct ticket){priority, i};
        inversions += i-j;
    }
    for (unsigned i = 0; i < n; ++i) {
        if (jobs[i].index > i + gain) gain = jobs[i].index - i;
        h = fold(fold(h, jobs[i].priority), jobs[i].index);
    }
    return fold(fold(h, inversions), gain);
}
