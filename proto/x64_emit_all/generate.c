#include "examples.h"

/* Build the encoder itself without a C runtime. The sanitizer harness uses
   its usual entry point and exercises the same code and syscall path. */
#ifdef BARE
__asm__(".global _start\n_start:\n call main\n mov %eax,%edi\n mov $60,%eax\n syscall");
#endif

static long syscall4(long nr, long a, long b, long d, long mode) {
    register long r10 __asm__("r10") = mode;
    __asm__ volatile ("syscall" : "+a"(nr) : "D"(a), "S"(b), "d"(d), "r"(r10)
                      : "rcx", "r11", "cc", "memory");
    return nr;
}

int main(void) {
    static const char *const paths[N_EXAMPLES] = {"echo.elf", "file.elf", "fib.elf", "dot.elf"};
    static XLayout out;
    static uint8_t image[IMAGE_CAP];
    for (int i = 0; i < N_EXAMPLES; ++i) {
        if (build(i,image,&out)) return 10+i;
        long fd = syscall4(257,-100,(long)paths[i],1|64|128,0700);
        if (fd < 0) return 20+i;
        size_t pos = 0;
        while (pos < out.size) {
            long n = syscall4(1,fd,(long)(image+pos),out.size-pos,0);
            if (n == -4) continue;
            if (n <= 0) return 30+i;
            pos += n;
        }
        if (syscall4(3,fd,0,0,0)) return 40+i;
    }
    return 0;
}
