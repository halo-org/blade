#include "renewals.h"

#include <limits.h>

/* Index by insertion order. The first minimum wins every deadline tie.
   UINT_MAX is outside the workload's clock range. */
uint64_t renewals_sample(uint64_t h, unsigned i, unsigned period, unsigned replaced) {
    unsigned due[128], tag[128];
    for (unsigned j = 0; j < 64; ++j) {
        due[j] = (i + 37*j)%period;
        tag[j] = j;
    }
    for (unsigned j = 0; j < replaced; ++j) {
        unsigned slot = (i + 17*j)%64;
        due[slot] = UINT_MAX;
        due[64+j] = (i + 3*j)%period;
        tag[64+j] = 64+slot;
    }
    for (unsigned j = 0; j < 64; ++j) {
        unsigned first = 0;
        for (unsigned k = 1; k < 64+replaced; ++k)
            if (due[k] < due[first]) first = k;
        h = fold(fold(h, due[first]), tag[first]);
        due[first] = UINT_MAX;
    }
    return h;
}
