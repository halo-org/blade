#include "bench.h"

enum { count = 1000000 };
const struct workload workload = {count, "elements", UINT64_C(0xd6fd6e2255493875)};
static uint64_t data[count];

void prepare(void) {
    uint64_t seed = 1;
    for (size_t i = 0; i < count; ++i) data[i] = random64(&seed);
}

static uint64_t median(uint64_t x, uint64_t y, uint64_t z) {
    if (x > y) {
        uint64_t t = x;
        x = y;
        y = t;
    }
    return z < x ? x : z > y ? y : z;
}

static void sort(uint64_t *a, size_t n) {
    while (n > 20) {
        uint64_t pivot = median(a[0], a[n / 2], a[n - 1]);
        size_t i = 0, j = n;
        for (;;) {
            while (a[i] < pivot) ++i;
            while (a[j - 1] > pivot) --j;
            if (i >= j - 1) break;
            uint64_t t = a[i];
            a[i++] = a[--j];
            a[j] = t;
        }
        /* Recurse on the smaller side to bound the stack by log2(n). */
        if (i < n - i) {
            sort(a, i);
            a += i;
            n -= i;
        } else {
            sort(a + i, n - i);
            n = i;
        }
    }
    for (size_t i = 1; i < n; ++i) {
        uint64_t v = a[i];
        size_t j = i;
        while (j && a[j - 1] > v) {
            a[j] = a[j - 1];
            --j;
        }
        a[j] = v;
    }
}

void run(void) {
    sort(data, count);
}

uint64_t checksum(void) {
    uint64_t h = 0;
    for (size_t i = 0; i < count; ++i) {
        check(!i || data[i - 1] <= data[i], "not sorted");
        h = fold(h, data[i]);
    }
    return h;
}
