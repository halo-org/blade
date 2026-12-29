#include "fileviews.h"

/* A matching name still fails if it contains a zero byte. A successful
   read clips to the destination rather than rejecting a short window. */
static uint64_t fetch(uint64_t h, const uint8_t *name, const uint8_t *path,
                      unsigned n, const uint8_t data[64], uint8_t out[67], unsigned room) {
    uint64_t used = UINT64_MAX;
    if (n && n < 4096 && !memchr(path, 0, n) && !memcmp(path, name, n)) {
        used = room < 64 ? room : 64;
        memcpy(out+1, data, used);
    }
    h = fold(h, used);
    for (unsigned i = 0; i < 67; ++i) h = fold(h, out[i]);
    return h;
}

uint64_t fileviews_sample(uint64_t h, unsigned seed, unsigned n, unsigned room) {
    uint8_t name[4096], path[4096], data[64], out[67];
    for (unsigned i = 0; i < n; ++i) {
        name[i] = 33 + (i*23 + seed)%94;
        h = fold(h, name[i]);
    }
    memcpy(path, name, n);
    memset(out, 165, sizeof out);
    for (unsigned i = 0; i < 64; ++i) data[i] = seed*7 + i*51;
    uint8_t last = name[n-1];
    path[n-1] ^= 1;
    h = fetch(h, name, path, n, data, out, room);
    name[n-1] = path[n-1] = 0;
    h = fetch(h, name, path, n, data, out, room);
    name[n-1] = path[n-1] = last;
    h = fetch(h, name, path, n, data, out, room);
    return fetch(h, name, path, n-1, data, out, room);
}
