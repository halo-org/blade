#ifndef BLADE_ISEL_KERNELS_H
#define BLADE_ISEL_KERNELS_H
#include "isel.h"

typedef uint64_t Word;
typedef Word (*Fn)(Word, Word, Word);
enum Kernel { DIVMOD, CLAMP, BITS, SEARCH, CRC32C, SUM, KERNELS };
extern const char *const names[KERNELS];
extern const Mir kernels[KERNELS];
extern const Fn reference[KERNELS];
#endif
