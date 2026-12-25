#include "kernels.h"

Word quicksort(Word base, Word lo, Word hi) {
    Word *a = (Word *)base;
    if (hi-lo < 2) return 0;
    Word end = hi-1, pivot = a[end], i = lo;
    for (Word j = lo; j < end; ++j) {
        Word x = a[j];
        if (x < pivot) {
            a[j] = a[i];
            a[i++] = x;
        }
    }
    a[end] = a[i];
    a[i] = pivot;
    quicksort(base,lo,i);
    quicksort(base,i+1,hi);
    return 0;
}

Word fib(Word n, Word unused, Word unused2) {
    (void)unused; (void)unused2;
    Word a = 0, b = 1;
    for (Word i = 0; i < n; ++i) {
        Word sum = a+b;
        a = b;
        b = sum;
    }
    return a;
}

Word dot(Word lhs, Word rhs, Word n) {
    const uint32_t *x = (const uint32_t *)lhs, *y = (const uint32_t *)rhs;
    Word total = 0;
    for (Word i = 0; i < n; ++i) total += (Word)x[i] * y[i];
    return total;
}

Word scan(Word base, Word n, Word key) {
    const uint8_t *s = (const uint8_t *)base;
    for (Word i = 0; i < n; ++i) if (s[i] == key) return i;
    return n;
}

static uint32_t ror(uint32_t x, int n) { return (x >> n) | (x << (32-n)); }
static uint32_t sigma(uint32_t x) { return ror(x,2) ^ ror(x,13) ^ ror(x,22); }

/* A scalar rotate/add workload, not a digest implementation. */
Word mix(Word base, Word n, Word salt) {
    const uint32_t *data = (const uint32_t *)base;
    uint32_t h = 0;
    for (Word i = 0; i < n; ++i) {
        Word bias = salt * (3+5) + 17 + salt/7;
        h = (sigma(h) + data[i]) ^ (uint32_t)bias;
    }
    return h;
}

Word btree_search(Word base, Word nodes, Word key) {
    const uint32_t *a = (const uint32_t *)base;
    Word node = 0;
    while (node < nodes) {
        unsigned i = 0;
        while (i < 16 && a[16*node + i] <= key) ++i;
        node = 17*node + 1 + i;
    }
    return node;
}

Word tail_sum(Word n, Word x, Word y) {
    if (!n) return x;
    return tail_sum(n-1,y,(x^n)+y);
}

Word picker(Word x, Word y, Word z) {
    return (x < y ? x*3 : y*5) + 9*((x<<2)+z);
}

Word stride(Word n, Word offset, Word bound) {
    Word total = 0;
    for (Word i = 3;; i += 2) {
        if (offset >= bound) __builtin_trap();
        if (i >= n) return total;
        total ^= i*17 + offset;
    }
}

Entry const reference[KERNELS] = {quicksort,fib,dot,scan,mix,btree_search,tail_sum,picker,stride};
