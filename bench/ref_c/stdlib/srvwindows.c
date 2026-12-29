#include "srvwindows.h"

static unsigned word(const uint8_t *p) {
    return 256u*p[0] + p[1];
}

/* Fixtures have a single pointer for the owner and one label for the
   target. The two size checks use the encoded and expanded lengths,
   respectively. No pointer chasing is needed to copy the record body. */
static unsigned read_srv(const uint8_t *rr, unsigned available) {
    if (available < 21 || word(rr) != 0xc00c || word(rr+2) != 33 || word(rr+4) != 1)
        return 0;
    unsigned n = word(rr+10);
    if (n+12 > available || rr[18] > 63 || n != rr[18]+8u || rr[n+11] != 0) return 0;
    return n+12;
}

static unsigned expand_srv(uint8_t *out, unsigned room, const uint8_t *packet,
                           const uint8_t *rr, unsigned n) {
    const uint8_t *name = packet + (word(rr) & 0x3fff);
    unsigned size = name[0]+2;
    if (size+n-2 > room) return 0;
    memcpy(out, name, size);
    memcpy(out+size, rr+2, n-2);
    return size+n-2;
}

uint64_t srvwindows_sample(uint64_t h, unsigned seed, unsigned owner, unsigned target) {
    uint8_t packet[160] = {0}, out[148];
    packet[12] = (uint8_t)owner;
    for (unsigned i = 0; i < owner; ++i) packet[13+i] = (uint8_t)('A' + (seed+i)%26);
    uint8_t *rr = packet + 14 + owner;
    rr[0] = 192;
    rr[1] = 12;
    rr[3] = 33;
    rr[5] = 1;
    for (unsigned i = 0; i < 4; ++i) rr[6+i] = (uint8_t)(255-seed-i*49);
    rr[11] = (uint8_t)(target+8);
    for (unsigned i = 0; i < 6; ++i) rr[12+i] = (uint8_t)(seed+i*101);
    rr[18] = (uint8_t)target;
    for (unsigned i = 0; i < target; ++i) rr[19+i] = (uint8_t)('a' + (seed+3*i)%26);
    h = fold(h, read_srv(rr, 19+target));
    unsigned n = read_srv(rr, 20+target);
    check(n != 0, "complete SRV");
    h = fold(h, n);
    h = fold(h, word(rr+6)*65536u + word(rr+8));
    for (unsigned i = 12; i < 18; i += 2) h = fold(h, word(rr+i));
    memset(out, 165, sizeof out);
    unsigned size = owner+target+20;
    for (unsigned room = size-1; room <= size; ++room) {
        h = fold(h, expand_srv(out+1, room, packet, rr, n));
        for (unsigned i = 0; i < sizeof out; ++i) h = fold(h, out[i]);
    }
    return h;
}
