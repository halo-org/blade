#ifndef BLADE_REF_PUMPS_H
#define BLADE_REF_PUMPS_H

#include "reference.h"

struct pump_queue {
    uint8_t data[128];
    size_t ready, pending;
};

uint64_t transfer_tick(uint64_t h, struct pump_queue *c, size_t writer, size_t ring,
                       const uint8_t *input, size_t n, size_t demand);

#endif
