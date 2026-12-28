#include "sequences.h"

size_t seq_count(const uint32_t *xs, size_t n, uint32_t cut) {
    size_t count = 0;
    for (size_t i = 0; i < n; ++i) count += xs[i] < cut;
    return count;
}

size_t seq_find(const uint32_t *xs, size_t n, uint32_t key, int reverse) {
    for (size_t i = 0; i < n; ++i) {
        size_t j = reverse ? n-1-i : i;
        if (xs[j] == key) return j;
    }
    return n;
}

int seq_any(const uint32_t *xs, size_t n, uint32_t key) {
    for (size_t i = 0; i < n; ++i) if (xs[i] == key) return 1;
    return 0;
}

int seq_all(const uint32_t *xs, size_t n, uint32_t cut) {
    for (size_t i = 0; i < n; ++i) if (xs[i] >= cut) return 0;
    return 1;
}

size_t seq_extreme(const uint32_t *xs, size_t n, uint32_t mask, int maximum) {
    size_t best = 0;
    for (size_t i = 1; i < n; ++i) {
        uint32_t x = xs[i] ^ mask, y = xs[best] ^ mask;
        if (maximum ? x > y : x < y) best = i;
    }
    return best;
}

uint64_t seq_fold(const uint32_t *xs, size_t n, uint64_t seed) {
    for (size_t i = 0; i < n; ++i) seed = 31*seed + xs[i];
    return seed;
}

uint64_t seq_indexed(const uint32_t *xs, size_t n, uint64_t seed) {
    for (size_t i = 0; i < n; ++i) seed += i*xs[i];
    return seed;
}

uint64_t seq_select(const uint32_t *xs, size_t n, uint64_t seed, uint32_t cut) {
    for (size_t i = 0; i < n; ++i) if (xs[i] < cut) seed += xs[i];
    return seed;
}

size_t seq_map(const uint32_t *xs, size_t n, uint32_t *out, uint32_t bias) {
    for (size_t i = 0; i < n; ++i) out[i] = 3*xs[i] + bias;
    return n;
}

size_t seq_filter(const uint32_t *xs, size_t n, uint32_t *out, uint32_t cut) {
    size_t used = 0;
    for (size_t i = 0; i < n; ++i) if (xs[i] < cut) out[used++] = xs[i];
    return used;
}

int seq_sorted(const uint32_t *xs, size_t n) {
    for (size_t i = 1; i < n; ++i) if (xs[i-1] > xs[i]) return 0;
    return 1;
}

/* Lower bound in descending order, including duplicate and missing keys. */
size_t seq_rank(const uint32_t *xs, size_t n, uint32_t key) {
    size_t first = 0;
    while (n) {
        size_t half = n/2;
        if (xs[first+half] > key) {
            first += half + 1;
            n -= half + 1;
        } else n = half;
    }
    return first;
}
