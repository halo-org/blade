#include "movefront.h"

/* Store the inverse permutation. Precisely the symbols ranked before
   the one we access move back one position. */
uint64_t movefront_sample(uint64_t h, unsigned seed, unsigned n, unsigned kinds) {
    check(seed < 64 && n && n <= 127 && kinds && kinds <= 64, "move-to-front limits");
    unsigned rank[64], symbol[64];
    for (unsigned j = 0; j < kinds; ++j) rank[j] = j;
    for (unsigned i = 0; i < n; ++i) {
        unsigned key = (19*seed + 17*i + (i*seed + i*i)%101)%kinds;
        if ((seed + i)%4 == 0) key = 0;
        unsigned pos = rank[key];
        h = fold(fold(h, key), pos);
        for (unsigned j = 0; j < kinds; ++j)
            if (rank[j] < pos) ++rank[j];
        rank[key] = 0;
    }
    for (unsigned j = 0; j < kinds; ++j) symbol[rank[j]] = j;
    for (unsigned j = 0; j < kinds; ++j) h = fold(h, symbol[j]);
    return h;
}
