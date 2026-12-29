#include "signedcuts.h"

#include <errno.h>
#include <inttypes.h>

/* strtoimax accepts a plus sign and extra leading zeroes. Enforce the
   field grammar before using it as the signed range check. */
static int parse(char *s, unsigned n, int64_t *out) {
    unsigned start = s[0] == '-';
    if (s[0] == '+' || n <= start || n-start > 19) return 0;
    char *end, saved = s[n];
    s[n] = 0;
    errno = 0;
    intmax_t value = strtoimax(s, &end, 10);
    s[n] = saved;
    if (errno || end != s+n || value < INT64_MIN || value > INT64_MAX) return 0;
    *out = (int64_t)value;
    return 1;
}

static size_t decimal(uint8_t *out, size_t room, int64_t value) {
    char text[21];
    size_t n = (size_t)snprintf(text, sizeof text, "%" PRId64, value);
    if (n > room) return 0;
    memcpy(out, text, n);
    return n;
}

uint64_t signedcuts_sample(uint64_t h, unsigned seed, unsigned digits, unsigned mode) {
    char text[22] = {0};
    unsigned sign = mode != 0, end = sign + digits;
    if (sign) text[0] = mode == 3 && seed%2 ? '+' : '-';
    memcpy(text+sign, "92233720368547758080", digits);
    text[end-1] = (char)('0' + seed%10);
    if (mode == 2) text[sign] = '0';
    for (unsigned i = 0; i <= end; ++i) {
        int64_t value = 0;
        int ok = parse(text, i, &value);
        h = fold(fold(h, ok), value);
        if (!ok) continue;
        uint8_t out[22], tmp[20];
        size_t n = decimal(tmp, sizeof tmp, value);
        memset(out, 165, sizeof out);
        for (size_t room = n-1; room <= n; ++room) {
            h = fold(h, decimal(out+1, room, value));
            for (size_t j = 0; j < sizeof out; ++j) h = fold(h, out[j]);
        }
    }
    return h;
}
