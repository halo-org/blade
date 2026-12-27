/* Host oracle for the checked-slice prefix kernel. One fixed-size record:
   count, output capacity, 256 words. Return the total and each prefix word. */
#include <stdint.h>
#include <stdio.h>

int main(void)
{
    enum { WORDS = 256 };
    uint32_t input[WORDS + 2], output[WORDS + 1];
    if (fread(input, sizeof input, 1, stdin) != 1) return 1;
    uint32_t count = input[0], total = 0;
    if (count > WORDS || input[1] < count || input[1] > WORDS) return 2;
    for (unsigned i = 0; i < count; ++i) {
        uint32_t x = input[i + 2], scale = x % 32 + 1;
        if (x > INT32_MAX) total -= x / scale;
        else total += x * scale;
        output[i + 1] = total ^ (x >> (total % 32));
    }
    output[0] = total;
    return fwrite(output, sizeof *output, count + 1, stdout) == count + 1 ? 0 : 3;
}
