#include "indices.h"

int read_bit(const uint64_t *words, size_t n, size_t index) {
    return index/64 < n && ((words[index/64] >> (index%64)) & 1);
}

int replace_bit(uint64_t *words, size_t n, size_t index, int set) {
    if (index/64 >= n) return 0;
    uint64_t before = words[index/64], mask = UINT64_C(1) << (index%64);
    words[index/64] = set ? before | mask : before & ~mask;
    return words[index/64] != before;
}

int order32(const void *left, const void *right) {
    uint32_t a = *(const uint32_t *)left, b = *(const uint32_t *)right;
    return (a > b) - (a < b);
}

int order64(const void *left, const void *right) {
    uint64_t a = *(const uint64_t *)left, b = *(const uint64_t *)right;
    return (a > b) - (a < b);
}

size_t first_equal32(const uint32_t *a, size_t n, uint32_t key) {
    const uint32_t *hit = bsearch(&key, a, n, sizeof *a, order32);
    if (!hit) return n;
    while (hit > a && hit[-1] == key) --hit;
    return (size_t)(hit-a);
}
