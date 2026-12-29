#include "logtails.h"

#include <inttypes.h>

/* Format into a temporary with room for snprintf's terminator. Only
   whole lines, without that terminator, belong in the log. */
static uint64_t attempt(uint64_t h, uint8_t out[65], unsigned used, unsigned limit,
                        unsigned level, uint64_t value, const char *tag, unsigned width) {
    char line[33];
    int valid = 1;
    for (unsigned i = 0; i < width; ++i)
        if (tag[i] < '!' || tag[i] > '~') valid = 0;
    int n = snprintf(line, sizeof line, "%c %016" PRIx64 " %.*s\n",
                     "DIWE"[level], value, (int)width, tag);
    check(n > 0 && (unsigned)n < sizeof line, "log formatting");
    int fits = valid && used + (unsigned)n <= limit;
    if (fits) {
        memcpy(out+1+used, line, (unsigned)n);
        used += (unsigned)n;
    }
    h = fold(fold(h, fits), used);
    for (unsigned i = 0; i < 65; ++i) h = fold(h, out[i]);
    return h;
}

uint64_t logtails_sample(uint64_t h, unsigned seed, unsigned width, unsigned prefix) {
    uint8_t out[65];
    char tag[12];
    memset(out, 165, sizeof out);
    for (unsigned i = 0; i < width; ++i) tag[i] = (char)('!' + (seed + i*17)%94);
    unsigned level = seed%4, end = prefix + 20 + width;
    uint64_t value = seed * UINT64_C(0xfedcba9876543211);
    char last = tag[width-1];
    tag[width-1] = seed%2 ? ' ' : 127;
    h = attempt(h, out, prefix, end, level, value, tag, width);
    tag[width-1] = last;
    h = attempt(h, out, prefix, end-1, level, value, tag, width);
    h = attempt(h, out, prefix, end, level, value, tag, width);
    return attempt(h, out, end, end, level, value+1, tag, width);
}
