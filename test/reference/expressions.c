/* Observe selected values and both final cells in distinct 12-bit fields.
   Use ordinary local variables, not the compiler's loan representation. */
#include <stdint.h>
#include <stdio.h>

static uint64_t evaluate(uint64_t i) {
    uint64_t left = i, right = 1023-i, x, y, z;
    if (i < 512) x = left += 3;
    else x = right += 5;
    if (i % 3 == 0) y = right += 7;
    else if (i % 2 == 0) y = left += 11;
    else y = right += 13;
    if (i % 5 == 0) z = left += 17;
    else z = x+y+(right += 19);
    uint64_t final_left = right+1+23+29, final_right = left+2;
    return z | (x << 12) | (y << 24) | (final_left << 36) | (final_right << 48);
}

int main(void) {
    uint64_t results[1024];
    for (unsigned i = 0; i < 1024; ++i) results[i] = evaluate(i);
    return fwrite(results, sizeof results, 1, stdout) != 1;
}
