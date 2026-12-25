/* Linux x86-64 launcher. FD 3 is the separately trusted statement,
 * stdin is the untrusted proof. Exit 0 for valid, 1 otherwise. */
#include "k2.h"

static struct k2_arena arena;
static uint8_t statement[7*K_CAP], proof[7*K_CAP];

static size_t load(unsigned fd, uint8_t *buf) {
    size_t n = 0;
    while (n < 7*K_CAP) {
        long count;
        __asm__ volatile("syscall" : "=a"(count)
                         : "a"(0), "D"(fd), "S"(buf+n), "d"(7*K_CAP-n)
                         : "rcx", "r11", "memory", "cc");
        if (!count) return n;
        if (count < 0) return 0;
        n += count;
    }
    return 0;
}

__asm__(".global _start\n_start: call verify\n");
__attribute__((noreturn)) void verify(void) {
    size_t ns = load(3, statement), np = load(0, proof);
    int ok = ns && np && k2_check(&arena, statement, ns, proof, np);
    __asm__ volatile("syscall" : : "a"(60), "D"(!ok) : "rcx", "r11", "memory", "cc");
    __builtin_unreachable();
}
