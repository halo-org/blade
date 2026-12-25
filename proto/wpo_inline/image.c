#include "native.h"
#include MIR

/* A complete static, freestanding x86-64 Linux ELF per policy. Print the
 * three binary results, so differences are visible without a host libc. */
void image(void) {
    unsigned char data[4096];
    U out[3];
    for (U j = 0; j < sizeof data; ++j) data[j] = 47 + j%13;
    for (unsigned j = 0; j < 3; ++j) out[j] = ROOTS[j]((U)data,sizeof data,15);
    long n = 1;
    __asm__ volatile("syscall" : "+a"(n) : "D"(1), "S"(out), "d"(sizeof out)
                     : "rcx", "r11", "cc", "memory");
    __asm__ volatile("syscall" :: "a"(231), "D"(n != sizeof out) : "rcx", "r11", "memory");
    __builtin_unreachable();
}
__asm__(".text\n.globl _start\n_start:\ncall image\n");
