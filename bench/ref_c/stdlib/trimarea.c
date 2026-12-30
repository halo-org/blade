#include "trimarea.h"

uint64_t trimarea_sample(uint64_t h, unsigned seed, unsigned n, unsigned side) {
    check(seed < 64 && n >= 2 && n <= 28 && side && side <= 11, "trimarea limits");
    unsigned x[28], y[28];
    for (unsigned i = 0; i < n; ++i) {
        x[i] = (7*i + 11*seed + (i + 5)*(seed + 3*i + 1)%53)%side;
        y[i] = (13*i + 5*seed + (i + seed + 3)*(i + 2*seed + 7)%61)%side;
        h = fold(fold(h, x[i]), y[i]);
    }
    unsigned best = 121, ties = 0;
    for (unsigned omit = 0; omit < n; ++omit) {
        unsigned west = side, east = 0, south = side, north = 0;
        for (unsigned j = 0; j < n; ++j) {
            if (j == omit) continue;
            if (x[j] < west) west = x[j];
            if (x[j] > east) east = x[j];
            if (y[j] < south) south = y[j];
            if (y[j] > north) north = y[j];
        }
        unsigned area = (east - west)*(north - south);
        h = fold(h, area);
        if (area < best) {
            best = area;
            ties = 0;
        }
        if (area == best) ++ties;
    }
    return fold(fold(h, best), ties);
}
