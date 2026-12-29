#include "segments.h"

/* The fixture grammar uses only %2e, %7E, %3A and %2F. Keep reserved
   colons encoded. Resolve parent segments by popping component offsets. */
static uint64_t canonical(const char *wire, char *dst, size_t capacity) {
    char result[64];
    size_t start[8], depth = 0, n = 0;
    int rooted = *wire == '/';
    const char *p = wire + rooted;
    while (*p) {
        size_t size = strcspn(p, "/");
        const char *end = p+size;
        if (!size || (size == 3 && !memcmp(p, "%2F", 3))) return UINT64_MAX;
        int parent = size == 4 && !memcmp(p, "%2e.", size);
        if (parent || (size == 1 && *p == '.')) {
            if (parent) {
                if (!depth) return UINT64_MAX;
                n = start[--depth];
            }
            if (!*end) result[n++] = '/';
        } else {
            start[depth++] = n;
            if (rooted || n) result[n++] = '/';
            if (size == 3 && !memcmp(p, "%7E", 3)) result[n++] = '~';
            else {
                memcpy(result+n, p, size);
                n += size;
            }
        }
        p = end + (*end != 0);
    }
    if (n > capacity) return UINT64_MAX;
    memcpy(dst, result, n);
    return n;
}

uint64_t walk_segments(uint64_t h, unsigned seed, unsigned count, unsigned mode) {
    char wire[128], dst[64];
    strcpy(wire, mode == 1 ? "home" : "/home");
    for (unsigned i = 0; i < count; ++i) {
        char part[] = "/a";
        part[1] = (char)('a' + (seed+7*i) % 26);
        strcat(wire, mode == 3 ? "/%3A" : part);
        strcat(wire, "/./q/%2e.");
    }
    if (mode == 2 && (seed & 1)) strcat(wire, "/");
    const char *suffix[] = {"/%7E", "/.", "/%2e."};
    strcat(wire, mode == 3 && (seed & 1) ? "/%2F" : suffix[seed%3]);
    for (const char *p = wire; *p; ++p) h = fold(h, (uint8_t)*p);
    memset(dst, 0xa5, sizeof dst);
    for (unsigned pass = 0; pass < 2; ++pass) {
        uint64_t n = canonical(wire, dst, pass ? sizeof dst : seed % 33);
        h = fold(h, n);
        for (size_t i = 0; i < sizeof dst; ++i) h = fold(h, (uint8_t)dst[i]);
    }
    return h;
}
