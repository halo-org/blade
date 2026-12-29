#include "adlercuts.h"

/* Reduce each component after every byte. The checkpoint does not
   restart the sum, so neither side relies on the driver's split. */
uint64_t adlercuts_sample(uint64_t h, unsigned seed, unsigned initial, unsigned cut) {
    uint32_t a = initial & 65535, b = initial >> 16;
    for (unsigned i = 0; i < 4096; ++i) {
        uint8_t x = (i & 7) ? 255 : (uint8_t)(i*37 + seed*19);
        a = (a + x) % 65521;
        b = (b + a) % 65521;
        if (i+1 == cut) {
            h = fold(h, b*65536 + a);
            h = fold(h, b*65536 + a);
        }
    }
    return fold(h, b*65536 + a);
}
