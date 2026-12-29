#include "partitions.h"

static int compare(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

/* Build a separate sorted list. Count keys below the query while removing
   duplicates, without depending on the order of the rejected partition. */
uint64_t selected_keys(uint64_t h, const uint64_t *keys, size_t n,
                       uint64_t mask, uint64_t query) {
    uint64_t chosen[96];
    size_t count = 0, used = 0, rank = 0;
    for (size_t i = 0; i < n; ++i)
        if (!(keys[i] & mask)) chosen[count++] = keys[i];
    qsort(chosen, count, sizeof *chosen, compare);
    h = fold(h, count);
    for (size_t i = 0; i < count; ++i) {
        h = fold(h, chosen[i]);
        if (i && chosen[i] == chosen[i-1]) continue;
        rank += chosen[i] < query;
        chosen[used++] = chosen[i];
    }
    h = fold(fold(h, used), rank);
    for (size_t i = 0; i < used; ++i) h = fold(h, chosen[i]);
    return h;
}
