#include "../mini_compile.c"
#include "cases.h"

int main(int argc, char **argv) {
    begin_cases(argc, argv);
    const char *program = "mov r0 4294967295\nmov r7 1\nadd r1 r0\nsub r2 r5\n"
                          "mul r6 r7\nxor r5 r4\nret\n";
    const uint8_t expected[] = {
        0xb8, 0xff, 0xff, 0xff, 0xff,  /* mov eax, 0xffffffff */
        0x41, 0xba, 1, 0, 0, 0,        /* mov r10d, 1 */
        0x48, 0x03, 0xc8,              /* add rcx, rax */
        0x49, 0x2b, 0xd0,              /* sub rdx, r8 */
        0x4d, 0x0f, 0xaf, 0xca,        /* imul r9, r10 */
        0x4c, 0x33, 0xc7,              /* xor r8, rdi */
        0xc3                           /* ret */
    };
    strcpy(source, program);
    char *p = source + strlen(program);
    for (int i = 7; i < lines; ++i, p += 4) memcpy(p, "ret\n", 4);
    run();
    check(length == sizeof expected + lines - 7, "code length");
    check(!memcmp(expected, code, sizeof expected), "x86 encoding");

    /* Walk the complete opcode x destination x source product and then
       vary all fields independently. Never execute the generated code. */
    const uint32_t edges[] = {0, 1, 255, 256, 65535, 65536, 0x7fffffff, 0x80000000, UINT32_MAX};
    const char *ops[] = {"add", "sub", "mul", "xor"};
    uint64_t seed = 47;
    size_t pos = 0, want = 0;
    unsigned alu = 0;
    memset(source, 0, sizeof source);
    for (int i = 0; i < lines; ++i) {
        int j = i % per_function, n;
        uint32_t r = (uint32_t)random64(&seed);
        if (j < regs) {
            unsigned block = i / per_function;
            if (block < sizeof edges / sizeof *edges) r = edges[block];
            n = snprintf(source + pos, 24, "mov r%d %u\n", j, r);
            want += j < 5 ? 5 : 6;
        } else if (j == per_function - 1) {
            n = snprintf(source + pos, 24, "ret\n");
            ++want;
        } else {
            if (alu < 256) r = alu;
            ++alu;
            unsigned op = r % 4;
            n = snprintf(source + pos, 24, "%s r%u r%u\n", ops[op], r / 4 % 8, r / 32 % 8);
            want += op == 2 ? 4 : 3;
        }
        check(n > 0 && n < 24, "test IR overflow");
        pos += (size_t)n;
    }
    feed(source, sizeof source);
    memset(code, 0xa5, sizeof code);
    run();
    check(length == want && code[length - 1] == 0xc3, "generated IR length");
    for (size_t i = length; i < sizeof code; ++i) check(code[i] == 0xa5, "code overrun");
    observe(code, length);
    finish_cases();
}
