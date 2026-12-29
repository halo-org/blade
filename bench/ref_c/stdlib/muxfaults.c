#include "muxfaults.h"

/* A peer may spend its initial grant of 64 bytes across both DATA
   frames. An overdraw fails on the final header byte before any payload
   is consumed, and subsequent input is ignored until reinitialization. */
uint64_t muxfaults_sample(uint64_t h, unsigned seed, uint64_t spent, uint64_t request) {
    int failed = spent + request > 64;
    size_t accepted = failed ? 0 : request;
    size_t cut = seed % 3;
    h = fold(h, spent+3);
    for (unsigned i = 0; i < spent; ++i) h = fold(h, (uint8_t)(seed+29*i));
    h = fold(fold(h, cut), cut);
    h = fold(fold(h, 3-cut+accepted), failed ? 5 : 0);
    h = fold(fold(h, 1+2*(seed%8)), request);
    for (unsigned i = 0; i < accepted; ++i) h = fold(h, (uint8_t)(seed+29*i));
    h = fold(fold(h, 64-spent-accepted), failed ? 2 : 0);
    h = fold(h, failed);
    h = fold(fold(h, failed ? 0 : 3), failed ? 5 : 0);
    return fold(fold(h, 3), 0);
}
