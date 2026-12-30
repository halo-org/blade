#include "blockerase.h"

uint64_t blockerase_sample(uint64_t h, unsigned seed, unsigned n, unsigned block) {
    check(seed < 64 && n && n <= 36 && block >= 2 && block <= 5, "block erase limits");
    uint8_t word[36];
    for (unsigned i = 0; i < n; ++i) {
        unsigned run = 1 + i/(seed%5 + 1);
        word[i] = seed*run*run%47%3;
        h = fold(h, word[i]);
    }
    /* Always remove the rightmost full block, then rescan for new neighbors. */
    unsigned size = n, removed = 0;
    for (;;) {
        unsigned end = size;
        while (end >= block) {
            const uint8_t *start = word + (end - block);
            if (memcmp(start, start + 1, block - 1) == 0) break;
            --end;
        }
        if (end < block) break;
        memmove(word + (end - block), word + end, size - end);
        size -= block;
        ++removed;
    }
    h = fold(fold(h, removed), size);
    unsigned seen[3] = {0};
    for (unsigned i = 0; i < size; ++i) {
        seen[word[i]] = 1;
        h = fold(h, word[i]);
    }
    return fold(h, seen[0] + seen[1] + seen[2]);
}
