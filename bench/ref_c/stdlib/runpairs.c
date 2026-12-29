#include "runpairs.h"

uint64_t runpairs_sample(uint64_t h, unsigned seed, unsigned n, unsigned width) {
    uint8_t input[128], encoded[256], decoded[128];
    check(n <= 128 && width, "run length inputs");
    for (unsigned i = 0; i < n; ++i)
        input[i] = (uint8_t)(17*seed + 29*((i + seed%width)/width));
    unsigned used = 0;
    for (unsigned i = 0; i < n;) {
        unsigned start = i++;
        while (i < n && input[i] == input[start]) ++i;
        encoded[used++] = (uint8_t)(i-start);
        encoded[used++] = input[start];
    }
    unsigned pos = 0;
    for (unsigned i = 0; i < used; i += 2) {
        unsigned length = encoded[i], value = encoded[i+1];
        check(length && length <= n-pos, "complete run");
        memset(decoded + pos, value, length);
        pos += length;
        h = fold(fold(h, length), value);
    }
    check(pos == n && memcmp(input, decoded, n) == 0, "run round trip");
    for (unsigned i = 0; i < n; ++i) h = fold(h, decoded[i]);
    return h;
}
