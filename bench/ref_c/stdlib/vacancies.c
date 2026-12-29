#include "vacancies.h"

/* Model reservations as independent presence bits in a byte array.
   A linear walk supplies the lowest free index, without a bit scan. */
uint64_t vacancies_sample(uint64_t h, unsigned i, unsigned attempts, unsigned stride) {
    uint8_t taken[64];
    memset(taken, 1, sizeof taken);
    for (unsigned j = 0; j < attempts; ++j) {
        unsigned page = (i + j*stride)%64;
        h = fold(fold(h, page), taken[page]);
        taken[page] = 0;
    }
    uint64_t occupied = 0;
    for (unsigned j = 0; j < 64; ++j) occupied |= (uint64_t)taken[j] << j;
    h = fold(h, occupied);
    for (unsigned j = 0; j < 64; ++j) {
        if (taken[j]) continue;
        taken[j] = 1;
        h = fold(h, j);
    }
    return h;
}
