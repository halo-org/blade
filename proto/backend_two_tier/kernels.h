#ifndef BLADE_TWO_TIER_KERNELS_H
#define BLADE_TWO_TIER_KERNELS_H

#include "backend.h"

enum Kernel { QUICKSORT, FIB, DOT, SCAN, MIX, KERNELS };
extern const char *const names[KERNELS];
extern Entry const reference[KERNELS];
void kernel(Module *m, enum Kernel k);

#endif
