#include "farwalk.h"

uint64_t farwalk_sample(uint64_t h, unsigned seed, unsigned n, unsigned side) {
    check(seed < 64 && n >= 1 && n <= 32 && side && side <= 11, "farwalk limits");
    unsigned x[32], y[32];
    for (unsigned i = 0; i < n; ++i) {
        x[i] = (7*i + 11*seed + (i + 5)*(seed + 3*i + 1)%53)%side;
        y[i] = (13*i + 5*seed + (i + seed + 3)*(i + 2*seed + 7)%61)%side;
        h = fold(fold(h, x[i]), y[i]);
    }
    unsigned total = 0;
    for (unsigned i = 0; i < n; ++i) {
        unsigned farthest = 0;
        for (unsigned j = 0; j < n; ++j) {
            unsigned dx = x[i] < x[j] ? x[j] - x[i] : x[i] - x[j];
            unsigned dy = y[i] < y[j] ? y[j] - y[i] : y[i] - y[j];
            if (dx + dy > farthest) farthest = dx + dy;
        }
        h = fold(h, farthest);
        total += farthest;
    }
    return fold(h, total);
}
