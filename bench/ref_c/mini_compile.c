#include "bench.h"

enum { lines = 50000, per_function = 100, regs = 8 };
const struct workload workload = {lines, "lines", UINT64_C(0xc8e78958eef6414b)};
static char source[lines * 24];
static uint8_t code[lines * 6];
static size_t length;

/* 500 functions. Each initializes eight virtual registers, computes with
   wrapping 64-bit arithmetic, and returns r0 in the SysV result register. */
void prepare(void) {
    static const char *const ops[] = {"add", "sub", "xor", "mul"};
    uint64_t seed = 6;
    size_t pos = 0;
    for (int i = 0; i < lines; ++i) {
        int n, j = i % per_function;
        uint32_t r = (uint32_t)random64(&seed);
        if (j < regs) {
            n = snprintf(source + pos, 24, "mov r%d %u\n", j, r);
        } else if (j == per_function - 1) {
            n = snprintf(source + pos, 24, "ret\n");
        } else {
            n = snprintf(source + pos, 24, "%s r%u r%u\n", ops[r % 4],
                         (r >> 2) % regs, (r >> 5) % regs);
        }
        check(n > 0 && n < 24, "IR overflow");
        pos += (size_t)n;
    }
}

static unsigned reg(const char *p) {
    /* RAX RCX RDX RSI RDI R8 R9 R10: no callee-saved registers. */
    static const uint8_t map[regs] = {0, 1, 2, 6, 7, 8, 9, 10};
    check(p[0] == 'r' && p[1] >= '0' && p[1] < '0' + regs, "invalid register");
    return map[p[1] - '0'];
}

static size_t compile(const char *p, uint8_t *out) {
    uint8_t *q = out;
    for (int i = 0; i < lines; ++i) {
        const char *op = p;
        if (!strncmp(p, "ret\n", 4)) {
            *q++ = 0xc3;
            p += 4;
            continue;
        }
        check(op[0] && op[1] && op[2] && op[3] == ' ', "invalid instruction");
        p += 4;
        unsigned dst = reg(p);
        check(p[2] == ' ', "missing second operand");
        p += 3;
        if (!memcmp(op, "mov", 3)) {
            uint64_t v = 0;
            check(*p >= '0' && *p <= '9', "missing immediate");
            while (*p >= '0' && *p <= '9') {
                v = v * 10 + (*p++ - '0');
                check(v <= UINT32_MAX, "immediate overflow");
            }
            /* mov r32, imm32 zero-extends to the full register. */
            if (dst >= 8) *q++ = 0x41;
            *q++ = 0xb8 | (dst & 7);
            for (int j = 0; j < 4; ++j) *q++ = (uint8_t)(v >> (8 * j));
        } else {
            unsigned src = reg(p);
            p += 2;
            *q++ = 0x48 | ((dst >> 3) << 2) | (src >> 3);
            if (!memcmp(op, "add", 3)) {
                *q++ = 0x03;
            } else if (!memcmp(op, "sub", 3)) {
                *q++ = 0x2b;
            } else if (!memcmp(op, "xor", 3)) {
                *q++ = 0x33;
            } else {
                check(!memcmp(op, "mul", 3), "invalid opcode");
                *q++ = 0x0f;
                *q++ = 0xaf;
            }
            *q++ = 0xc0 | ((dst & 7) << 3) | (src & 7);
        }
        check(*p++ == '\n', "expected newline");
    }
    check(*p == 0, "trailing IR");
    return (size_t)(q - out);
}

void run(void) {
    length = compile(source, code);
}

uint64_t checksum(void) {
    uint64_t h = length;
    for (size_t i = 0; i < length; ++i) h = fold(h, code[i]);
    return h;
}
