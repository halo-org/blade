#include "../simd_dot.c"

int main(void) {
    float expected = 0;
    for (int i = 0; i < 10000; ++i) {
        a[i] = (i % 17 - 8) * 0.25f;
        b[i] = (i % 11 - 5) * 0.5f;
        expected += a[i] * b[i];
    }
    a[count - 1] = 7.5f;
    b[count - 1] = -3;
    run();
    check(result == expected - 22.5f, "dot vs scalar");
}
