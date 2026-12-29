#include "ranks.h"

struct row { uint32_t key, id; };

/* Biasing the high bit gives signed order without narrowing conversions. */
static int compare_rows(const void *left, const void *right) {
    const struct row *a = left, *b = right;
    uint32_t x = a->key ^ 0x80000000u, y = b->key ^ 0x80000000u;
    if (x != y) return (x > y) - (x < y);
    return (b->id > a->id) - (b->id < a->id);
}

uint64_t ranked_rows(uint64_t h, unsigned seed, unsigned n, unsigned groups) {
    struct row rows[128];
    for (unsigned i = 0; i < n; ++i) {
        unsigned bucket = (i*29 + seed) % groups;
        rows[i] = (struct row){bucket - groups/2, i};
    }
    qsort(rows, n, sizeof *rows, compare_rows);
    for (unsigned i = 0; i < n; ++i)
        h = fold(fold(h, rows[i].key), rows[i].id);
    for (unsigned i = 0; i < 8; ++i) {
        uint32_t query = (seed*17 + i*7) % (groups+2) - groups/2 - 1;
        unsigned first = 0, end = 0;
        for (unsigned j = 0; j < n; ++j) {
            first += (rows[j].key ^ 0x80000000u) < (query ^ 0x80000000u);
            end += (rows[j].key ^ 0x80000000u) <= (query ^ 0x80000000u);
        }
        h = fold(fold(h, first), end);
    }
    return h;
}
