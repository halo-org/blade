#ifndef BLADE_LINUX_SYSCALL_H
#define BLADE_LINUX_SYSCALL_H
#include "rt.h"

/* Linux takes argument four in r10, unlike the SysV C calling convention. */
static inline Result syscall6(long nr, long a, long b, long c,
                              long d, long e, long f) {
    register long r10 __asm__("r10") = d;
    register long r8 __asm__("r8") = e;
    register long r9 __asm__("r9") = f;
    __asm__ volatile("syscall" : "+a"(nr)
                     : "D"(a), "S"(b), "d"(c), "r"(r10), "r"(r8), "r"(r9)
                     : "rcx", "r11", "cc", "memory");
    if ((U64)nr >= (U64)-4095) return (Result){0, (int)-nr};
    return (Result){nr, 0};
}
#endif
