#include "branches.h"

/* Keep all entries contiguous. No knowledge of leaf sizes or separators. */
static size_t rank_key(const struct ordered *a, uint64_t key) {
    size_t first = 0, end = a->size;
    while (first < end) {
        size_t m = first + (end-first)/2;
        if (a->items[m].key < key) first = m+1;
        else end = m;
    }
    return first;
}

int ordered_put(struct ordered *a, uint64_t key, uint64_t value) {
    size_t i = rank_key(a, key);
    if (i == a->size || a->items[i].key != key) {
        if (a->size == 128) return 0;
        memmove(a->items+i+1, a->items+i, (a->size-i) * sizeof *a->items);
        ++a->size;
    }
    a->items[i] = (struct ordered_item){key, value};
    return 1;
}

int ordered_drop(struct ordered *a, uint64_t key) {
    size_t i = rank_key(a, key);
    if (i == a->size || a->items[i].key != key) return 0;
    --a->size;
    memmove(a->items+i, a->items+i+1, (a->size-i) * sizeof *a->items);
    return 1;
}

const struct ordered_item *ordered_bound(const struct ordered *a, uint64_t key) {
    size_t i = rank_key(a, key);
    return i == a->size ? NULL : &a->items[i];
}

const struct ordered_item *ordered_edge(const struct ordered *a, int last) {
    if (!a->size) return NULL;
    return &a->items[last ? a->size-1 : 0];
}

size_t ordered_scan(const struct ordered *a, uint64_t lo, uint64_t hi,
                    uint64_t keys[128], uint64_t values[128]) {
    size_t n = 0;
    for (size_t i = rank_key(a, lo); i < a->size && a->items[i].key <= hi; ++i) {
        keys[n] = a->items[i].key;
        values[n++] = a->items[i].value;
    }
    return n;
}
