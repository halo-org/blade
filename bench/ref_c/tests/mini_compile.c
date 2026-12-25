#include "../mini_compile.c"

int main(void) {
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
}
