#include "kernels.h"

static Word quicksort(Word base, Word lo, Word hi) {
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

static Word fib(Word n, Word unused, Word unused2) {
    (void)unused; (void)unused2;
    Word a = 0, b = 1;
    for (Word i = 0; i < n; ++i) {
        Word sum = a+b;
        a = b;
        b = sum;
    }
    return a;
}

static Word dot(Word lhs, Word rhs, Word n) {
    const Word *x = (const Word *)lhs, *y = (const Word *)rhs;
    Word total = 0;
    for (Word i = 0; i < n; ++i) total += x[i] * y[i];
    return total;
}

static Word scan(Word base, Word n, Word key) {
    const uint8_t *s = (const uint8_t *)base;
    for (Word i = 0; i < n; ++i) if (s[i] == key) return i;
    return n;
}

static uint32_t ror(uint32_t x, int n) { return (x >> n) | (x << (32-n)); }
static uint32_t sigma(uint32_t x) { return ror(x,2) ^ ror(x,13) ^ ror(x,22); }

/* A scalar rotate/add workload, not a digest implementation. */
static Word mix(Word base, Word n, Word salt) {
    const uint32_t *data = (const uint32_t *)base;
    uint32_t h = 0;
    for (Word i = 0; i < n; ++i) {
        Word bias = salt * (3+5) + 17;
        h = (sigma(h) + data[i]) ^ (uint32_t)bias;
    }
    return h;
}

Entry const reference[KERNELS] = {quicksort,fib,dot,scan,mix};
