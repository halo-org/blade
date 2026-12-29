#include "pageorder.h"

/* Tags 0..63 identify the original leases. Renewals have the high
   generation bit set. Sorting a second time interleaves both groups. */
struct lease {
    unsigned time, serial, tag;
};

static int earlier(const void *a, const void *b) {
    const struct lease *x = a, *y = b;
    if (x->time != y->time) return x->time < y->time ? -1 : 1;
    return (int)x->serial - (int)y->serial;
}

static uint64_t expire(uint64_t h, struct lease item, uint64_t *mask) {
    uint64_t bit = UINT64_C(1) << (item.tag%64);
    check((*mask & bit) != 0, "live page at expiry");
    *mask -= bit;
    return fold(fold(fold(h, item.time), item.tag), *mask);
}

uint64_t pageorder_sample(uint64_t h, unsigned seed, unsigned take, unsigned period) {
    struct lease leases[64];
    uint64_t mask = UINT64_MAX;
    for (unsigned i = 0; i < 64; ++i)
        leases[i] = (struct lease){(seed+i*13)%period, i, i};
    qsort(leases, 64, sizeof *leases, earlier);
    for (unsigned i = 0; i < take; ++i) h = expire(h, leases[i], &mask);
    unsigned start = leases[take-1].time, issued = 0;
    for (unsigned i = 0; i < 64; ++i) {
        uint64_t bit = UINT64_C(1) << i;
        if (mask & bit) continue;
        unsigned at = start + (seed + 5*issued)%period;
        leases[issued] = (struct lease){at, 64+issued, 64+i};
        ++issued;
        mask += bit;
        h = fold(fold(h, i), mask);
    }
    check(issued == take && mask == UINT64_MAX, "all leases renewed");
    qsort(leases, 64, sizeof *leases, earlier);
    for (unsigned i = 0; i < 64; ++i) h = expire(h, leases[i], &mask);
    check(!mask, "all leases expired");
    return h;
}
