/* From this directory, with the bootstrapped compiler on PATH:
 * blade build --emit=obj --emit-header=words.h --nonfunc words.blade -o words.o
 * readelf -a words.o
 * gcc -O2 -Wl,-z,text -fPIE -pie host.c words.o -o pie && ./pie
 * gcc -O2 -Wl,-z,text -fno-pie -no-pie host.c words.o -o plain && ./plain
 */
#include <assert.h>
#include "words.h"
#include <string.h>

struct Stats {
    uint64_t sum;
    uint64_t count;
};

int main(void) {
    const uint8_t input[] = { 'a', 0, 'Z', 0xff, 'm' };
    const uint8_t expected[] = { 'A', 0, 'Z', 0xff, 'M', 42 };
    uint8_t output[] = { 0, 0, 0, 0, 0, 42 };
    struct Stats result = { 0, 0 };
    uint8_t full[65];
    memset(full, 0xff, sizeof full);

    assert(weighted(1, 2, 3, 4, 5, 6) == 91);
    assert(weighted(0, 0, 0, 0, UINT32_MAX, 0) == 5ULL * UINT32_MAX);
    assert(checksum(input, 0) == 0);
    assert(checksum(input, sizeof input) == 551);
    assert(checksum(full, 64) == 16320);
    assert(checksum(full, 65) == 0);
    assert(upper(input, sizeof input, output, sizeof input - 1) == 0);
    assert(output[0] == 0);
    assert(upper(full, 65, output, sizeof output) == 0);
    assert(memcmp(output, (const uint8_t[]){ 0, 0, 0, 0, 0, 42 }, sizeof output) == 0);
    assert(upper(input, sizeof input, output, sizeof output) == sizeof input);
    assert(memcmp(output, expected, sizeof output) == 0);
    assert(initials(0) == 472 + 'A');
    assert(initials(3) == 472 + 'D');
    assert(initials(UINT64_MAX) == 0);
    assert(record(&result, input, sizeof input) == sizeof input);
    assert(result.sum == 551 && result.count == sizeof input);
    return 0;
}
