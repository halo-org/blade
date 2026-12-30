#include "ropejoins.h"

/* The two shortest ropes are the root and the smaller child of a min
   heap. Remove the root, then replace the new root with their sum. */
static void sift(unsigned *heap, unsigned count, unsigned i) {
    while (2*i + 1 < count) {
        unsigned child = 2*i + 1;
        if (child + 1 < count && heap[child + 1] < heap[child]) ++child;
        if (heap[i] <= heap[child]) return;
        unsigned tmp = heap[i];
        heap[i] = heap[child];
        heap[child] = tmp;
        i = child;
    }
}

uint64_t ropejoins_sample(uint64_t h, unsigned seed, unsigned n, unsigned limit) {
    check(seed < 64 && n && n <= 64 && limit && limit <= 128, "rope limits");
    unsigned heap[64], cost = 0;
    for (unsigned i = 0; i < n; ++i) {
        heap[i] = 1 + (13*seed + 19*i + (5*i*i + 7*seed*i + 9)%101)%limit;
        h = fold(h, heap[i]);
    }
    for (unsigned i = n/2; i; --i) sift(heap, n, i - 1);
    while (n > 1) {
        unsigned first = heap[0];
        heap[0] = heap[--n];
        sift(heap, n, 0);
        h = fold(fold(h, first), heap[0]);
        heap[0] += first;
        cost += heap[0];
        sift(heap, n, 0);
    }
    return fold(h, cost);
}
