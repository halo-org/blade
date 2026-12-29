#ifndef BLADE_REF_SPLITCRC_H
#define BLADE_REF_SPLITCRC_H

#include "reference.h"

uint64_t packet_crc(uint64_t h, unsigned seed, unsigned n, unsigned gap);

#endif
