#ifndef BLADE_V3_KERNELS_H
#define BLADE_V3_KERNELS_H

#include "backend.h"

enum Kernel { QUICKSORT, FIB, DOT, SCAN, MIX, BTREE, TAIL_SUM, PICKER, STRIDE, KERNELS };
extern const char *const names[KERNELS];
extern Entry const reference[KERNELS];
void pressure_case(Module *m);
void kernel(Module *m, enum Kernel k);

size_t image_size(enum Kernel, const Image *, int execute);
#endif
