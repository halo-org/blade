#include "heatwait.h"

/* A reading retires every colder day on top of the pending stack. */
uint64_t heatwait_sample(uint64_t h, unsigned seed, unsigned n, unsigned levels) {
    check(seed < 64 && n && n <= 64 && levels && levels <= 16, "temperature limits");
    unsigned value[64], pending[64], wait[64] = {0}, top = 0, total = 0;
    for (unsigned i = 0; i < n; ++i) {
        value[i] = (7*i + 3*seed + (i*i + 5*seed*i)%43)%levels;
        while (top && value[pending[top - 1]] < value[i]) {
            unsigned j = pending[--top];
            wait[j] = i - j;
            total += wait[j];
        }
        pending[top++] = i;
    }
    for (unsigned i = 0; i < n; ++i) h = fold(fold(h, value[i]), wait[i]);
    return fold(h, total);
}
