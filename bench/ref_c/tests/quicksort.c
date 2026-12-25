#include "../quicksort.c"

static int compare(const void *lhs, const void *rhs) {
    uint64_t a = *(const uint64_t *)lhs, b = *(const uint64_t *)rhs;
    return (a > b) - (a < b);
}

int main(void) {
    uint64_t seed = 42, ref[257];
    for (size_t n = 0; n <= 257; ++n) {
        for (unsigned mode = 0; mode < 5; ++mode) {
            for (size_t i = 0; i < n; ++i) {
                uint64_t r = random64(&seed);
                uint64_t cases[] = {i, n - i, UINT64_MAX, r % 4, r};
                data[i] = ref[i] = cases[mode];
            }
            sort(data, n);
            qsort(ref, n, sizeof *ref, compare);
            check(!memcmp(ref, data, n * sizeof *ref), "quicksort vs qsort");
        }
    }
}
