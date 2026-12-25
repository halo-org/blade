#ifndef BLADE_WPO_NATIVE_H
#define BLADE_WPO_NATIVE_H
typedef unsigned long U;
typedef struct { U a, b; } Pair;
typedef U (*Kernel)(U,U,U);
#ifdef __clang__
#define NOIPA __attribute__((noinline))
#else
#define NOIPA __attribute__((noipa))
#endif
#endif
