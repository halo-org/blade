// Linux: independent theorem on fd 3, certificate on stdin. One arg selects T20.
#include "kernel.h"
static size_t read_all(int fd, void *base, size_t cap) {
    size_t used=0; uint8_t extra;
    for (;;) {
        long n;
        void *p = used < cap ? (uint8_t *)base+used : &extra;
        __asm__ volatile("syscall" : "=a"(n) : "a"(0), "D"(fd), "S"(p),
            "d"(used < cap ? cap-used : 1) : "rcx", "r11", "memory");
        if (n == -4) continue;
        if (!n) return used;
        if (n<0 || used==cap) return SIZE_MAX;
        used += n;
    }
}
__asm__(".text; .globl _start; _start: mov (%rsp),%rdi; call run");
_Noreturn void run(long argc) {
    static union { Goal small; Circuit wide; } g;
    static union { Arena small; Replay wide; } a;
    static int proof[65536];
    size_t cap = argc==1 ? sizeof(Goal) : sizeof(Circuit);
    int status=2;
    if (argc<=2 && read_all(3,&g,cap)==cap) {
        size_t n=read_all(0,proof,sizeof proof);
        if (n<=sizeof proof) status=argc==1 ? !check_goal(&g.small,(const uint8_t *)proof,n,&a.small)
            : (n%sizeof(int) || !refute(&g.wide,proof,n/sizeof(int),&a.wide));
    }
    __asm__ volatile("syscall" : : "a"(60), "D"(status) : "rcx", "r11", "memory");
    __builtin_unreachable();
}
