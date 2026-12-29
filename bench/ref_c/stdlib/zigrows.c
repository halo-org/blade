#include "zigrows.h"

/* Each full down-and-up cycle visits the end rows once and all other
   rows twice. The last cycle may stop at either visit. */
uint64_t zigrows_sample(uint64_t h, unsigned seed, unsigned n, unsigned rows) {
    check(seed < 64 && n && n <= 127 && rows >= 2 && rows <= 11, "zigzag limits");
    unsigned period = 2*(rows - 1);
    uint8_t data[127];
    for (unsigned i = 0; i < n; ++i) data[i] = (uint8_t)(23*seed + 73*i + i/3);
    for (unsigned r = 0; r < rows; ++r) {
        uint8_t row[127];
        unsigned used = 0;
        for (unsigned i = 0; i + r < n; i += period) {
            row[used++] = data[i + r];
            unsigned back = i + period - r;
            if (r && r + 1 < rows && back < n) row[used++] = data[back];
        }
        h = fold(h, used);
        for (unsigned i = 0; i < used; ++i) h = fold(h, row[i]);
    }
    return h;
}
