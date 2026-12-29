#include "activetags.h"

uint64_t activetags_sample(uint64_t h, unsigned seed, unsigned clients, unsigned hold) {
    unsigned ready[64] = {0};
    check(clients && clients <= 64 && hold, "client count and hold time");
    for (unsigned tick = 0; tick < 128; ++tick) {
        unsigned tag = (seed + tick*13 + tick/7) % clients;
        int allowed = tick >= ready[tag];
        if (allowed) ready[tag] = tick + hold + 2*(tag%4);
        uint64_t active = 0;
        unsigned count = 0;
        for (unsigned j = 0; j < clients; ++j) {
            if (ready[j] > tick) {
                active |= UINT64_C(1) << j;
                ++count;
            }
        }
        h = fold(fold(fold(fold(h, tag), allowed), count), active);
    }
    return h;
}
