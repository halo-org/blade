#include "halftri.h"

uint64_t halftri_sample(uint64_t h, unsigned seed, unsigned n, unsigned side) {
    check(seed < 64 && n >= 3 && n <= 20 && side && side <= 11, "halftri limits");
    unsigned x[20], y[20];
    for (unsigned i = 0; i < n; ++i) {
        x[i] = (7*i + 11*seed + (i + 5)*(seed + 3*i + 1)%53)%side;
        y[i] = (13*i + 5*seed + (i + seed + 3)*(i + 2*seed + 7)%61)%side;
        h = fold(fold(h, x[i]), y[i]);
    }
    /* The shoelace sum is twice the signed area. */
    unsigned incident[20] = {0}, triangles = 0;
    for (unsigned i = 0; i < n; ++i) {
        for (unsigned j = i + 1; j < n; ++j) {
            for (unsigned k = j + 1; k < n; ++k) {
                unsigned a = x[i]*y[j] + x[j]*y[k] + x[k]*y[i];
                unsigned b = x[i]*y[k] + x[j]*y[i] + x[k]*y[j];
                if (a%2 == b%2) continue;
                ++incident[i];
                ++incident[j];
                ++incident[k];
                ++triangles;
            }
        }
    }
    for (unsigned i = 0; i < n; ++i) h = fold(h, incident[i]);
    return fold(h, triangles);
}
