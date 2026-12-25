#include "x86.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double now(void)
{
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) abort();
    return t.tv_sec + t.tv_nsec * 1e-9;
}

int main(void)
{
    static const unsigned char loop[] = {
        0x48, 0x03, 0x07,       /* add rax,[rdi] */
        0x48, 0x31, 0xc3,       /* xor rbx,rax */
        0x48, 0xc1, 0xc3, 7,    /* rol rbx,7 */
        0x48, 0x89, 0x1f,       /* mov [rdi],rbx */
        0x48, 0x83, 0xe9, 1,    /* sub rcx,1 */
        0x75, 0xed              /* jnz loop */
    };
    enum { ITERATIONS = 500000, STEPS = ITERATIONS * 6, RUNS = 5 };
    static X86 x;
    uint8_t memory[2 * PAGE] = {0}, permissions[2];
    uint64_t a = 0, b = 0, m = 1;
    for (unsigned i = 0; i < ITERATIONS; ++i) {
        a += m;
        b ^= a;
        m = b = (b << 7) | (b >> 57);
    }
    double elapsed[RUNS];
    for (int i = 0; i < RUNS; ++i) {
        if (!x86_init(&x, 0, sizeof memory, memory, permissions, PAGE)) abort();
        permissions[0] = READ | EXEC;
        permissions[1] = READ | WRITE;
        x.cpu.gpr[RDI] = PAGE;
        x.cpu.gpr[RCX] = ITERATIONS;
        memcpy(memory, loop, sizeof loop);
        uint64_t init = 1;
        memcpy(memory + PAGE, &init, sizeof init);
        double start = now();
        for (unsigned j = 0; j < STEPS; ++j)
            if (x86_step(&x, NULL) != STEP) abort();
        double t = now() - start;
        if (x.cpu.rip != sizeof loop || x.cpu.gpr[RCX] || x.cpu.gpr[RAX] != a ||
            x.cpu.gpr[RBX] != b || memcmp(memory + PAGE, &m, sizeof m)) abort();
        int j = i;
        while (j > 0 && elapsed[j - 1] > t) {
            elapsed[j] = elapsed[j - 1];
            --j;
        }
        elapsed[j] = t;
    }
    printf("sim_mips=%.3f (median of %d runs x %d instructions)\n",
           STEPS * 1e-6 / elapsed[RUNS / 2], RUNS, STEPS);
}
