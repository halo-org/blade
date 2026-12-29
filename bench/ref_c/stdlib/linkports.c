#include "linkports.h"

/* Build the escaped tag directly. Validation precedes the space check
   and neither failure writes any part of the opening tag. */
uint64_t linkports_sample(uint64_t h, unsigned seed, uint64_t width, uint64_t port) {
    uint8_t out[128] = {0};
    char label[65], tag[128];
    memset(label, 'a' + seed%26, 64);
    label[64] = 0;
    size_t used = 0;
    for (unsigned round = 0; round < 2; ++round) {
        unsigned n = (unsigned)width + (round ? 0 : seed%2);
        size_t cap = round ? sizeof out : seed%121;
        if (round && !port) port = 80;
        if (round && port > 65535) port = 443;
        int len = snprintf(tag, sizeof tag, "<a href=%chttps://%.*s:%05u/?a=1&amp;b=2%c>",
                           34, (int)n, label, (unsigned)port, 34);
        check(len > 0 && (size_t)len <= sizeof tag - 4, "anchor length");
        int valid = n <= 63 && port && port <= 65535;
        size_t required = valid ? (size_t)len : 0;
        if (valid && required <= cap) {
            used = required;
            memcpy(out, tag, used);
        }
        h = fold(h, !valid ? 10 : used ? 0 : 3);
        h = fold(fold(h, used), required);
        for (size_t i = 0; i < sizeof out; ++i) h = fold(h, out[i]);
        if (used) break;
    }
    memcpy(out+used, "</a>", 4);
    h = fold(h, used+4);
    for (size_t i = 0; i < sizeof out; ++i) h = fold(h, out[i]);
    return h;
}
