/* Freestanding x86-64 Linux checker. Read one certificate from stdin;
 * exit 0 if valid, 1 if invalid, 2 on input error or oversize. */
#include "k1.h"

static K1 arena;
static uint8_t buf[65536 + 1];

void *memset(void *p, int value, size_t n) {
    uint8_t *s = p;
    for (size_t i = 0; i < n; ++i) s[i] = (uint8_t)value;
    return p;
}
int memcmp(const void *a, const void *b, size_t n) {
    const uint8_t *x = a, *y = b;
    for (size_t i = 0; i < n; ++i) if (x[i] != y[i]) return x[i] - y[i];
    return 0;
}

__asm__(".text\n.globl _start\n_start:\ncall run");
_Noreturn void run(void) {
    int status = 2;
    size_t size = 0;
    while (size < sizeof buf) {
        long n;
        __asm__ volatile("syscall" : "=a"(n)
            : "a"(0), "D"(0), "S"(buf+size), "d"(sizeof buf-size)
            : "rcx", "r11", "memory");
        if (!n) { status = !k1_check(&arena, buf, size); break; }
        if (n == -4) continue; /* EINTR */
        if (n < 0) break;
        size += (size_t)n;
    }
    __asm__ volatile("syscall" : : "a"(60), "D"(status) : "rcx", "r11", "memory");
    __builtin_unreachable();
}
