#include "argviews.h"

/* Rotate the first lookup and include one index past the table. A failed
   copy must preserve the entire previous result, including its guards. */
uint64_t argviews_sample(uint64_t h, unsigned seed, unsigned n, unsigned count) {
    uint8_t data[130], out[132];
    for (unsigned i = 0; i <= n; ++i) data[i] = seed*37 + i*11;
    memset(out, 165, sizeof out);
    const struct { const uint8_t *text; unsigned len; } args[] = {
        {data, 0}, {data, n}, {data+1, n-1}, {data, n+1}, {data+1, n}
    };
    h = fold(h, count);
    for (unsigned i = seed; i <= seed+count; ++i) {
        unsigned index = i%(count+1), room = n-1 + i%3;
        uint64_t copied = UINT64_MAX;
        if (index < count && args[index].len <= room) {
            copied = args[index].len;
            memcpy(out+1, args[index].text, copied);
        }
        h = fold(fold(fold(h, index), room), copied);
        for (size_t j = 0; j < sizeof out; ++j) h = fold(h, out[j]);
    }
    return h;
}
