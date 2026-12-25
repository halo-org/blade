#include "lex.h"

uint32_t scalar(const Byte *s, uint32_t n, Token *out) {
    uint32_t count = 0, i = 0;
    while (i < n) {
        uint32_t start = i;
        Kind k = kind[s[i++]];
        if (k == GAP) {
            while (i < n && kind[s[i]] == GAP) ++i;
            continue;
        }
        if (k >= IDENT) {
            while (i < n && word(s[i])) ++i;
            k = classify(s + start, n - start, i - start);
        } else if (k == STRING) i = quoted(s, n, i, &k);
        out[count++] = (Token){start, i - start, k};
    }
    return count;
}
