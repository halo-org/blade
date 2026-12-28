#include "../simd_dot.c"
#include "cases.h"

enum { prefix = 10000, suffix = 97 };
_Static_assert(sizeof(float) == 4, "f32 inputs");

static void exercise(float expected) {
    /* The entire gap between these windows is zero on both sides. */
    feed(a, prefix * sizeof *a);
    feed(b, prefix * sizeof *b);
    feed(a + count - suffix, suffix * sizeof *a);
    feed(b + count - suffix, suffix * sizeof *b);
    run();
    check(result == expected, "ordered dot result");
    uint64_t bits = checksum();
    observe(&bits, sizeof bits);
}

int main(int argc, char **argv) {
    begin_cases(argc, argv);
    float expected = 0;
    for (int i = 0; i < prefix; ++i) {
        a[i] = (i % 17 - 8) * 0.25f;
        b[i] = (i % 11 - 5) * 0.5f;
        expected += a[i] * b[i];
    }
    a[count - 1] = 7.5f;
    b[count - 1] = -3;
    exercise(expected - 22.5f);

    /* The 32-lane sum cancels the large terms before adding one. A
       sequential sum rounds away the one and would return zero. */
    memset(a, 0, prefix * sizeof *a);
    a[count - 1] = 0;
    a[0] = 0x1p24f;
    a[1] = 1;
    a[lanes] = -0x1p24f;
    b[0] = b[1] = b[lanes] = 1;
    exercise(1);

    /* Dyadic products stay exact in any order, including the final lane. */
    uint64_t seed = 18;
    expected = 0;
    for (int i = 0; i < prefix + suffix; ++i) {
        int j = i < prefix ? i : count - suffix + i - prefix;
        a[j] = ((int)(random64(&seed) % 33) - 16) * 0.125f;
        b[j] = ((int)(random64(&seed) % 33) - 16) * 0.25f;
        expected += a[j] * b[j];
    }
    exercise(expected);
    finish_cases();
}
