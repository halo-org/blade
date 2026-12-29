#include "schedslots.h"

uint64_t schedslots_sample(uint64_t h, unsigned seed, unsigned people, unsigned width) {
    uint8_t busy[128] = {0};
    unsigned starts[128], used = 0, count = 0, run = 0;
    check(people <= 13 && width && width <= 13, "calendar limits");
    for (unsigned person = 0; person < people; ++person) {
        for (unsigned k = 0; k < 6; ++k) {
            unsigned start = (41*person + 17*k + seed*(k+1) + person*k)%125;
            unsigned length = 1 + (person+k+seed)%4;
            memset(busy+start, 1, length);
        }
    }
    for (unsigned tick = 0; tick < 128; ++tick) {
        if (busy[tick]) {
            ++used;
            run = 0;
        } else if (++run >= width) {
            starts[count++] = tick + 1 - width;
        }
    }
    h = fold(fold(fold(h, used), count), count ? starts[0] : 128);
    for (unsigned i = 0; i < count; ++i) h = fold(h, starts[i]);
    return h;
}
