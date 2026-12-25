/* Linux x86-64: k3 3<theorem.vc <certificate. The binary VC is
 * supplied independently of the proof. Exit 0 valid, 1 invalid, 2 I/O. */
#include "k3.h"

static size_t read_file(int fd, uint8_t *p, size_t limit) {
    size_t used = 0;
    uint8_t extra;
    for (;;) {
        long n;
        uint8_t *buf = used < limit ? p + used : &extra;
        size_t cap = used < limit ? limit - used : 1;
        __asm__ volatile("syscall" : "=a"(n)
            : "a"(0), "D"(fd), "S"(buf), "d"(cap) : "rcx", "r11", "memory");
        if (n == -4) continue; /* EINTR */
        if (!n) return used;
        if (n < 0 || used == limit) return SIZE_MAX;
        used += (size_t)n;
    }
}

__asm__(".text; .globl _start; _start: call run");
_Noreturn void run(void) {
    static K3Goal g;
    static K3Arena arena;
    static uint8_t bytes[65536], vc[2048];
    int status = 2;
    size_t size = read_file(3, vc, sizeof vc);
    if (size <= sizeof vc && k3_decode(&g, vc, size)) {
        size_t n = read_file(0, bytes, sizeof bytes);
        if (n <= sizeof bytes) status = !k3_check(&g, bytes, n, &arena);
    }
    __asm__ volatile("syscall" : : "a"(60), "D"(status) : "rcx", "r11", "memory");
    __builtin_unreachable();
}
