#include "ringrelay.h"

/* Linear FIFOs give an independent model of wrapped reads and skips.
   Leave any refused part of the transfer in the upstream queue. */
static unsigned clip(unsigned n, unsigned capacity) {
    return n < capacity ? n : capacity;
}

uint64_t ringrelay_sample(uint64_t h, unsigned seed, unsigned up, unsigned down) {
    uint8_t src[96], a[63], b[33], out[17];
    unsigned left = 0, right = 0;
    for (unsigned i = 0; i < sizeof src; ++i) src[i] = seed*31 + i*17;
    memset(out, 165, sizeof out);
    for (unsigned t = 0; t < 24; ++t) {
        unsigned offered = 1 + (seed + t*13)%63;
        unsigned add = clip(offered, up-left);
        memcpy(a+left, src+(seed + t*3)%32, add);
        left += add;
        unsigned sent = clip(clip(left, 17), down-right);
        memcpy(b+right, a, sent);
        right += sent;
        left -= sent;
        memmove(a, a+sent, left);
        unsigned got = clip((seed + t*7)%18, right);
        memcpy(out, b, got);
        right -= got;
        memmove(b, b+got, right);
        h = fold(fold(fold(h, add), sent), got);
        for (size_t j = 0; j < sizeof out; ++j) h = fold(h, out[j]);
        h = fold(fold(h, left), left ? a[0] : 256);
        h = fold(fold(h, right), right ? b[0] : 256);
    }
    for (unsigned i = 0; i < left; ++i) h = fold(h, a[i]);
    for (unsigned i = 0; i < right; ++i) h = fold(h, b[i]);
    return h;
}
