#include "dnsheads.h"

/* Treat the six network-order words as fixed-width numeric fields.
   Keep the initial fields when the read falls outside the size limits. */
uint64_t dnsheads_sample(uint64_t h, unsigned seed, unsigned n, unsigned room) {
    uint8_t wire[65536] = {0};
    for (unsigned i = 0; i < 16; ++i) wire[i] = 31*i + seed;
    wire[65534] = 222;
    wire[65535] = 231;
    h = fold(h, wire[n-1]);
    uint16_t fields[6] = {1, 2, 3, 4, 5, 6};
    int read = n >= 12 && n <= UINT16_MAX;
    h = fold(h, read ? 12 : 0);
    for (unsigned i = 0; i < 6; ++i) {
        if (read) fields[i] = wire[2*i]*256 + wire[2*i+1];
        h = fold(h, fields[i]);
    }
    int write = room >= 12 && room <= UINT16_MAX;
    h = fold(h, write ? 12 : 0);
    if (write) {
        const unsigned order[] = {0, 1, 5, 2, 3, 4};
        fields[1] ^= 0x8100;
        for (unsigned i = 0; i < 6; ++i) {
            uint16_t value = fields[order[i]];
            wire[2*i] = value >> 8;
            wire[2*i+1] = value;
        }
    }
    h = fold(h, wire[room-1]);
    for (unsigned i = 0; i < 16; ++i) h = fold(h, wire[i]);
    return h;
}
