#include "pathstack.h"

static unsigned digit(unsigned ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    ch |= 32;
    check(ch >= 'a' && ch <= 'f', "path hex");
    return 10 + ch - 'a';
}

uint64_t pathstack_sample(uint64_t h, unsigned seed, unsigned n, unsigned stride) {
    uint8_t wire[270] = "/root", path[270];
    unsigned marks[60], pos = 5;
    const char *hex = "0123456789ABCDEF";
    check(n <= 29 && stride, "path bounds");
    for (unsigned j = 0; j < n; ++j) {
        unsigned ch = 'a' + (seed+j)%26;
        wire[pos++] = '/';
        if (j%2) {
            wire[pos++] = '%';
            wire[pos++] = hex[ch/16];
            wire[pos++] = hex[ch%16];
        } else wire[pos++] = ch;
        const char *part = j%3 == 1 ? "/." : "/%7e";
        if ((seed+j)%stride == 0) part = j%2 ? "/%2e." : "/..";
        while (*part) wire[pos++] = *part++;
    }
    memcpy(wire+pos, "/end", 4);
    pos += 4;
    h = fold(h, pos);
    for (unsigned i = 0; i < pos; ++i) h = fold(h, wire[i]);

    unsigned used = 0, depth = 0;
    for (unsigned i = 0; i < pos;) {
        unsigned begin = used;
        check(wire[i] == '/', "path slash");
        path[used++] = wire[i++];
        while (i < pos && wire[i] != '/') {
            unsigned ch = wire[i++];
            if (ch == '%') {
                check(i+2 <= pos, "path escape");
                ch = 16*digit(wire[i]) + digit(wire[i+1]);
                i += 2;
            }
            path[used++] = (uint8_t)ch;
        }
        if (used == begin+2 && path[begin+1] == '.') used = begin;
        else if (used == begin+3 && !memcmp(path+begin+1, "..", 2)) {
            check(depth > 0, "path underflow");
            used = marks[--depth];
        } else marks[depth++] = begin;
    }
    check(used >= 9 && used <= pos, "path length");
    h = fold(h, used);
    for (unsigned i = 0; i < used; ++i) h = fold(h, path[i]);
    return h;
}
