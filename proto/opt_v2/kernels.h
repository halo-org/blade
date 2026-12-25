#ifndef BLADE_TWO_TIER_KERNELS_H
#define BLADE_TWO_TIER_KERNELS_H

#include "backend.h"

enum Kernel { QUICKSORT, FIB, DOT, SCAN, MIX, TAIL_SUM, PICKER, STRIDE, KERNELS };
extern const char *const names[KERNELS];
extern Entry const reference[KERNELS];
void pressure_case(Module *m);
void kernel(Module *m, enum Kernel k);

#endif
