#include "splitcrc.h"

/* Check a contiguous packet one bit at a time. The Blade driver instead
   extends two running states over slices on either side of a gap. */
static uint32_t crc(const uint8_t *packet, unsigned n, uint32_t poly) {
    uint32_t s = UINT32_MAX;
    for (unsigned i = 0; i < n; ++i) {
        s ^= packet[i];
        for (unsigned k = 0; k < 8; ++k) s = (s >> 1) ^ ((s & 1) ? poly : 0);
    }
    return ~s;
}

uint64_t packet_crc(uint64_t h, unsigned seed, unsigned n, unsigned gap) {
    uint8_t packet[132];
    check(n <= sizeof packet - 4, "CRC packet length");
    unsigned split = seed % (n+1);
    for (unsigned i = 0; i < n; ++i) {
        unsigned pos = i < split ? i : i+gap;
        packet[i] = (uint8_t)(seed*19+pos*73);
    }
    const uint32_t polys[] = {0xedb88320u, 0x82f63b78u};
    for (unsigned i = 0; i < 2; ++i) {
        uint32_t word = crc(packet, n, polys[i]);
        h = fold(h, word);
        for (unsigned j = 0; j < 4; ++j) packet[n+j] = (uint8_t)(word >> (8*j));
        h = fold(h, crc(packet, n+4, polys[i]));
        packet[n+(seed%4)] ^= (uint8_t)(1u << ((seed/4)%8));
        h = fold(h, crc(packet, n+4, polys[i]));
    }
    return h;
}
