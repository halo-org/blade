#include "leasehits.h"

/* Keep the oldest key first. A full cache reuses the victim's page
   immediately, so the occupied page numbers always form a prefix. */
uint64_t leasehits_sample(uint64_t h, unsigned seed, unsigned width, unsigned extra) {
    struct entry { unsigned key, page; } cache[64];
    unsigned used = 0;
    uint64_t mask = 0;
    check(width && width <= 64 && extra <= 17, "cache capacity");
    for (unsigned i = 0; i < 128; ++i) {
        unsigned key = i%5 ? (seed + 3*i + i/7) % (width + extra) : 0;
        unsigned pos = 0;
        while (pos < used && cache[pos].key != key) ++pos;
        int hit = pos < used;
        unsigned page;
        if (!hit && used < width) {
            page = used++;
            mask |= UINT64_C(1) << page;
        } else {
            if (!hit) pos = 0;
            page = cache[pos].page;
            memmove(cache + pos, cache + pos + 1, (used-pos-1)*sizeof *cache);
        }
        cache[used-1] = (struct entry){key, page};
        h = fold(fold(fold(fold(h, key), hit), page), mask);
    }
    for (unsigned i = 0; i < used; ++i)
        h = fold(fold(h, cache[i].key), cache[i].page);
    return h;
}
