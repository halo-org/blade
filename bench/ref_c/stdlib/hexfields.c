#include "hexfields.h"

/* Require an entire field of one to sixteen hex digits. The end pointer
   also rejects an embedded zero followed by more input. */
static int parse(const char *text, unsigned n, uint64_t *value) {
    if (!n || n > 16) return 0;
    char *end;
    uint64_t result = strtoull(text, &end, 16);
    if (end != text+n) return 0;
    *value = result;
    return 1;
}

uint64_t hexfields_sample(uint64_t h, unsigned seed, unsigned n, unsigned mark) {
    char text[18] = {0};
    for (unsigned i = 0; i < n; ++i)
        text[i] = "0123456789AbCdEf"[(seed+7*i)%16];
    text[seed%n] = (char)mark;
    for (unsigned i = 0; i < n; ++i) h = fold(h, text[i]);
    uint64_t value = UINT64_MAX;
    int present = 0;
    for (unsigned i = 0; i <= n; ++i) {
        char next = text[i];
        text[i] = 0;
        int ok = parse(text, i, &value);
        text[i] = next;
        if (ok) present = 1;
        h = fold(fold(fold(h, ok), present), value);
    }
    return h;
}
