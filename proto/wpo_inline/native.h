#ifndef BLADE_WPO_NATIVE_H
#define BLADE_WPO_NATIVE_H
typedef unsigned long U;
typedef struct { U a, b; } Pair;
typedef U (*Kernel)(U,U,U);
#define NOIPA __attribute__((noipa))
#endif
