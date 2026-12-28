#include "../quicksort.c"
#include "cases.h"

static int compare(const void *lhs, const void *rhs) {
    uint64_t a = *(const uint64_t *)lhs, b = *(const uint64_t *)rhs;
    return (a > b) - (a < b);
}

static void exercise(uint32_t n, uint64_t *seed) {
    uint64_t ref[4096];
    for (unsigned mode = 0; mode < 8; ++mode) {
        data[0] = UINT64_MAX;
        data[n + 1] = 0;
        for (uint32_t i = 0; i < n; ++i) {
            uint64_t r = random64(seed);
            uint64_t cases[] = {i, n - i, UINT64_MAX, r % 4, r, i % 17,
                                i < n / 2 ? i : n - i, (i % 2 ? UINT64_MAX : 0) ^ i};
            data[i + 1] = ref[i] = cases[mode];
        }
        feed(&n, sizeof n);
        feed(data, (n + 2) * sizeof *data);
        sort(data + 1, n);
        qsort(ref, n, sizeof *ref, compare);
        check(!memcmp(ref, data + 1, n * sizeof *ref), "quicksort vs qsort");
        check(data[0] == UINT64_MAX && !data[n + 1], "quicksort outside subrange");
        observe(data, (n + 2) * sizeof *data);
    }
}

int main(int argc, char **argv) {
    begin_cases(argc, argv);
    uint64_t seed = 42;
    for (uint32_t n = 0; n <= 257; ++n) exercise(n, &seed);
    for (uint32_t n = 1023; n <= 1025; ++n) exercise(n, &seed);
    exercise(4096, &seed);
    finish_cases();
}
