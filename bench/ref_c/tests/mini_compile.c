#include "../mini_compile.c"
#include "cases.h"

static void exercise(size_t want) {
    feed(source, sizeof source);
    memset(code, 0xa5, sizeof code);
    run();
    check(length == want, "generated IR length");
    for (size_t i = length; i < sizeof code; ++i) check(code[i] == 0xa5, "code overrun");
    complete(code, length);
}

/* Decode the emitted register-only subset as data. Never execute it. */
static void returns(uint64_t expected, int functions) {
    uint64_t r[16] = {0};
    for (size_t p = 0; p < length;) {
        unsigned op = code[p++];
        if (op == 0xc3) {
            check(r[0] == expected, "translated expression result");
            memset(r, 0, sizeof r);
            --functions;
        } else if (op == 0x41 || (op & 0xf8) == 0xb8) {
            unsigned hi = op == 0x41;
            check(p + hi + 4 <= length, "short immediate");
            if (hi) op = code[p++];
            check((op & 0xf8) == 0xb8, "mov encoding");
            uint32_t imm = 0;
            for (int j = 0; j < 4; ++j) imm |= (uint32_t)code[p++] << (8 * j);
            r[8 * hi + (op & 7)] = imm;
        } else {
            check((op & 0xfa) == 0x48 && p + 2 <= length, "unknown prefix");
            unsigned alu = code[p++];
            if (alu == 0x0f) check(p + 2 <= length && code[p++] == 0xaf, "imul encoding");
            unsigned mod = code[p++];
            check(mod >= 0xc0, "unexpected memory operand");
            unsigned dst = ((op & 4) << 1) | ((mod >> 3) & 7);
            unsigned src = ((op & 1) << 3) | (mod & 7);
            switch (alu) {
                case 0x03: r[dst] += r[src]; break;
                case 0x2b: r[dst] -= r[src]; break;
                case 0x33: r[dst] ^= r[src]; break;
                case 0x0f: r[dst] *= r[src]; break;
                default: check(0, "unexpected ALU opcode");
            }
        }
    }
    check(functions == 0 && code[length - 1] == 0xc3, "wrong return count");
}

static void pressure(void) {
    /* The IR has no stack operations. Keep every register live while
       threading one dependency through the entire instruction budget. */
    const char *ops[] = {"add", "sub", "xor", "mul"};
    uint64_t values[regs];
    size_t pos = 0, want = 0;
    for (int i = 0; i < lines; ++i) {
        int n;
        if (i < regs) {
            unsigned v = UINT32_MAX - 2u * (unsigned)i;
            values[i] = v;
            n = snprintf(source + pos, 24, "mov r%d %u\n", i, v);
            want += i < 5 ? 5 : 6;
        } else if (i == lines - 1) {
            n = snprintf(source + pos, 24, "ret\n");
            ++want;
        } else {
            unsigned src = (unsigned)(i + 1) % regs, dst = (src + 1) % regs;
            unsigned op = (unsigned)(i + i / regs) % 4;
            n = snprintf(source + pos, 24, "%s r%u r%u\n", ops[op], dst, src);
            want += op == 3 ? 4 : 3;
            if (op == 0) values[dst] += values[src];
            if (op == 1) values[dst] -= values[src];
            if (op == 2) values[dst] ^= values[src];
            if (op == 3) values[dst] *= values[src];
        }
        check(n > 0 && n < 24, "deep IR overflow");
        pos += (size_t)n;
    }
    exercise(want);
    returns(values[0], 1);
}

static void constants(void) {
    /* Pair a pre-folded constant with its expression. Reversible
       operations preserve r0 through each 100-instruction function. */
    const char *ops[] = {"add", "sub", "xor", "xor"};
    size_t pos = 0;
    for (int i = 0; i < lines; ++i) {
        int j = i % per_function, folded = i / per_function % 2, n;
        if (!j) n = snprintf(source + pos, 24, "mov r0 %d\n", folded ? 15 : 7);
        else if (j == 1) n = snprintf(source + pos, 24, "mov r1 %d\n", folded ? 0 : 8);
        else if (j == 99) n = snprintf(source + pos, 24, "ret\n");
        else n = snprintf(source + pos, 24, "%s r0 r1\n", j == 2 ? "add" : ops[(j - 3) % 4]);
        check(n > 0 && n < 24, "constant IR overflow");
        pos += (size_t)n;
    }
    exercise((2 * 5 + 97 * 3 + 1) * (lines / per_function));
    returns(15, lines / per_function);
}

/* Exercise decimal zero padding, both register banks, and wrapping
   products. Each add/sub and xor/xor pair must cancel before the return. */
static void products(uint32_t x, uint32_t y) {
    size_t pos = 0, want = 0;
    for (int i = 0; i < lines / 10; ++i) {
        unsigned r = 1 + i % (regs - 1);
        int digits = 1 + i % 13;
        int n = snprintf(source + pos, sizeof source - pos,
            "mov r0 %0*u\nmov r%u %0*u\nmul r0 r%u\nmul r0 r%u\n"
            "add r0 r%u\nsub r0 r%u\nxor r0 r%u\nxor r0 r%u\nmul r0 r%u\nret\n",
            digits, x, r, digits, y, r, r, r, r, r, r, r);
        check(n > 0 && (size_t)n < sizeof source - pos, "product IR overflow");
        pos += (size_t)n;
        want += 5 + (r < 5 ? 5 : 6) + 3 * 4 + 4 * 3 + 1;
    }
    exercise(want);
    returns((uint64_t)x * y * y * y, lines / 10);
}

/* Fill the entire source, placing the final newline immediately before
   the terminating NUL. The high register bank fills the entire output. */
static void at_capacity(unsigned r) {
    static const unsigned reg_code[] = {0, 1, 2, 6, 7, 8, 9, 10};
    static const uint32_t values[] = {0, 1, INT32_MAX, UINT32_C(1) << 31, UINT32_MAX};
    unsigned width = r < 5 ? 5 : 6;
    size_t pos = 0;
    for (unsigned i = 0; i < lines; ++i) {
        char line[25];
        int digits = i + 1 == lines ? 15 : 16;
        int n = snprintf(line, sizeof line, "mov r%u %0*u\n", r, digits, values[i % 5]);
        check(n == 8 + digits && pos + (size_t)n < sizeof source, "capacity layout");
        memcpy(source + pos, line, (size_t)n);
        pos += (size_t)n;
    }
    check(pos + 1 == sizeof source, "capacity terminator");
    source[pos] = 0;
    exercise(width * lines);
    for (unsigned i = 0; i < lines; ++i) {
        const uint8_t *p = code + width * i;
        if (width == 6) check(*p++ == 0x41, "high register bank");
        check(*p++ == 0xb8 + reg_code[r] % 8, "register mapping");
        for (unsigned j = 0; j < 4; ++j)
            check(*p++ == (uint8_t)(values[i % 5] >> (8 * j)), "padded immediate");
    }
}

static void self_operand(const char *op, uint64_t expected) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 5; ++i) {
        unsigned r = 1 + i % (regs - 1);
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 0\nmov r%u 4294967295\n%s r%u r%u\nadd r0 r%u\nret\n",
                         r, op, r, r, r);
        check(n > 0 && (size_t)n < sizeof source - pos, "self-operand IR overflow");
        pos += (size_t)n;
        want += 5 + (r < 5 ? 5 : 6) + (!strcmp(op, "mul") ? 4 : 3) + 3 + 1;
    }
    exercise(want);
    returns(expected, lines / 5);
}

static void malformed(const char *name) {
    const char *bad = NULL;
    if (!strcmp(name, "branch")) bad = "jmp r0 r1\n";
    if (!strcmp(name, "spill")) bad = "mov r8 1\n";
    if (!strcmp(name, "overflow")) bad = "mov r0 4294967296\n";
    if (!strcmp(name, "operand")) bad = "mul r7 r9\n";
    if (!strcmp(name, "newline")) bad = "sub r0 r1 ";
    if (!strcmp(name, "trailing")) bad = "ret\nret\n";
    if (!strcmp(name, "crlf")) bad = "add r1 r0\r\n";
    if (!strcmp(name, "missing")) bad = "mov r2 \n";
    if (!strcmp(name, "negative")) bad = "mov r3 -1\n";
    if (!strcmp(name, "padded")) bad = "mov r7 0004294967296\n";
    if (!strcmp(name, "comma")) bad = "sub r2,r1\n";
    if (!strcmp(name, "tab")) bad = "mul\tr1 r0\n";
    if (!strcmp(name, "truncated")) bad = "";
    if (!strcmp(name, "prefix")) bad = "xor x7 r1\n";
    if (!strcmp(name, "ret-name")) bad = "ret";
    if (!strcmp(name, "mov-name")) bad = "mov";
    if (!strcmp(name, "dst")) bad = "mov ";
    if (!strcmp(name, "dst-prefix")) bad = "mov r";
    if (!strcmp(name, "separator")) bad = "mov r0";
    if (!strcmp(name, "value")) bad = "mov r0 ";
    if (!strcmp(name, "last-digit")) bad = "mov r0 4294967295";
    if (!strcmp(name, "src-prefix")) bad = "add r6 r";
    if (!strcmp(name, "src-digit")) bad = "sub r7 r0";
    if (!strcmp(name, "wide-reg")) bad = "mov r\xff 1\n";
    if (!strcmp(name, "wide-digit")) bad = "mov r1 \xff\n";
    if (!strcmp(name, "large")) bad = "mov r1 18446744073709551615\n";
    if (!strcmp(name, "hex")) bad = "mov r1 0xffffffff\n";
    if (!strcmp(name, "plus")) bad = "mov r0 +1\n";
    check(bad != NULL, "unknown error case");
    int position = lines - 1;
    if (!strcmp(name, "prefix")) position = 0;
    if (!strcmp(name, "tab")) position = per_function;
    if (!strcmp(name, "comma")) position = lines / 2;
    for (int i = 0; i < position; ++i) memcpy(source + 4 * i, "ret\n", 4);
    strcpy(source + 4 * position, bad);
    feed(source, sizeof source);
    finish_cases();
    run();
}

/* A 32-bit immediate move must discard the nonzero upper half of a
   previous product. Read the overwritten value before clearing it. */
static void overwrite(uint32_t value) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 8; ++i) {
        unsigned r = 1 + i % (regs - 1);
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r%u 4294967295\nmul r%u r%u\nmov r%u %u\nmov r0 1\n"
                         "sub r0 r%u\nxor r%u r%u\nadd r0 r%u\nret\n",
                         r, r, r, r, value, r, r, r, r);
        check(n > 0 && (size_t)n < sizeof source - pos, "overwrite IR overflow");
        pos += (size_t)n;
        want += 2 * (r < 5 ? 5 : 6) + 4 + 5 + 3 * 3 + 1;
    }
    exercise(want);
    returns(1 - (uint64_t)value, lines / 8);
}

/* A register written by one operation becomes the source for the
   next. Rotate the pair across both banks and decode every return. */
static void dependencies(uint32_t x, uint32_t y) {
    size_t pos = 0, want = 0;
    for (int i = 0; i < lines / 8; ++i) {
        unsigned a = 1 + i % (regs - 1), b = 1 + (i + 3) % (regs - 1);
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u 4294967295\nmov r%u %u\nmul r%u r%u\n"
                         "xor r0 r%u\nsub r%u r%u\nmul r0 r%u\nret\n",
                         x, a, b, y, a, b, a, b, a, b);
        check(n > 0 && (size_t)n < sizeof source - pos, "dependency IR overflow");
        pos += (size_t)n;
        want += 5 + (a < 5 ? 5 : 6) + (b < 5 ? 5 : 6) + 4 + 3 + 3 + 4 + 1;
    }
    exercise(want);
    uint64_t product = (uint64_t)UINT32_MAX * y;
    returns((x ^ product) * (y - product), lines / 8);
}

/* Subtract into a temporary, then consume it in reverse operand order.
   Every group returns x * (y - x) with unsigned 64-bit wraparound. */
static void reversed_pair(uint32_t x, uint32_t y) {
    size_t pos = 0, want = 0;
    for (int i = 0; i < lines / 5; ++i) {
        unsigned r = 1 + i % (regs - 1);
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nsub r%u r0\nmul r0 r%u\nret\n", x, r, y, r, r);
        check(n > 0 && (size_t)n < sizeof source - pos, "reverse pair overflow");
        pos += (size_t)n;
        want += 5 + (r < 5 ? 5 : 6) + 3 + 4 + 1;
    }
    exercise(want);
    returns(x * (y - (uint64_t)x), lines / 5);
}

/* Swap without scratch space. A reversed source and destination in
   any XOR changes the following difference or its wrapped product. */
static void swapped_pair(uint32_t x, uint32_t y) {
    size_t pos = 0, want = 0;
    for (int i = 0; i < lines / 10; ++i) {
        unsigned r = 1 + i % (regs - 1);
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nxor r0 r%u\nxor r%u r0\nxor r0 r%u\n"
                         "sub r0 r%u\nmul r%u r0\nxor r0 r%u\nadd r0 r%u\nret\n",
                         x, r, y, r, r, r, r, r, r, r);
        check(n > 0 && (size_t)n < sizeof source - pos, "swap overflow");
        pos += (size_t)n;
        want += 5 + (r < 5 ? 5 : 6) + 6 * 3 + 4 + 1;
    }
    exercise(want);
    uint64_t difference = (uint64_t)y - x, product = difference * x;
    returns((difference ^ product) + product, lines / 10);
}

/* Give a product two independent consumers before joining the results.
   Rotate through every ordered pair of distinct non-return registers. */
static void fork_join(uint32_t x, uint32_t y, uint32_t z) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 10; ++i) {
        unsigned a = 1 + i % 7, b = 1 + (i + 1 + i / 7 % 6) % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nmov r%u %u\nmul r%u r0\nadd r0 r%u\n"
                         "xor r%u r%u\nsub r%u r0\nmul r0 r%u\nadd r0 r%u\nret\n",
                         x, a, y, b, z, a, b, b, a, a, b, a);
        check(n > 0 && (size_t)n < sizeof source - pos, "fork IR overflow");
        pos += (size_t)n;
        want += 5 + (a < 5 ? 5 : 6) + (b < 5 ? 5 : 6) + 2 * 4 + 4 * 3 + 1;
    }
    exercise(want);
    uint64_t product = (uint64_t)x * y, sum = (uint64_t)x + z;
    returns(sum * (z ^ product) + (product - sum), lines / 10);
}

/* Read a product twice, then overwrite its register before the last
   addition. Keep both the original and overwritten values observable. */
static void replace_product(uint32_t x, uint32_t y, uint32_t z) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 10; ++i) {
        unsigned a = 1 + i % 7, b = 1 + (i + 1 + i / 7 % 6) % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r%u %u\nmov r%u %u\nmul r%u r%u\nmov r0 %u\nxor r0 r%u\n"
                         "sub r%u r%u\nmov r%u %u\nmul r0 r%u\nadd r0 r%u\nret\n",
                         a, x, b, y, a, b, z, a, b, a, a, z, b, a);
        check(n > 0 && (size_t)n < sizeof source - pos, "replace IR overflow");
        pos += (size_t)n;
        want += 2 * (a < 5 ? 5 : 6) + (b < 5 ? 5 : 6) + 5 + 2 * 4 + 3 * 3 + 1;
    }
    exercise(want);
    uint64_t product = (uint64_t)x * y;
    returns((z ^ product) * (y - product) + z, lines / 10);
}

/* Reconstruct the negation of the first input in the second register.
   The return uses both the sum before cancellation and its residue. */
static void recover(uint32_t x, uint32_t y, uint32_t z) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 8; ++i) {
        unsigned a = 1 + i % 7, b = 1 + (i + 1 + i / 7 % 6) % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nmov r%u %u\nadd r%u r%u\n"
                         "xor r0 r%u\nsub r%u r%u\nmul r0 r%u\nret\n",
                         z, a, x, b, y, a, b, a, b, a, b);
        check(n > 0 && (size_t)n < sizeof source - pos, "recovery IR overflow");
        pos += (size_t)n;
        want += 5 + (a < 5 ? 5 : 6) + (b < 5 ? 5 : 6) + 3 * 3 + 4 + 1;
    }
    exercise(want);
    returns((z ^ ((uint64_t)x + y)) * (0 - (uint64_t)x), lines / 8);
}

/* Translate the factored difference of squares, then reuse the second
   input after the product. Check against separate wide squares. */
static void squares(uint32_t x, uint32_t y) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 8; ++i) {
        unsigned a = 1 + i % 7, b = 1 + (i + 1 + i / 7 % 6) % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nmov r%u %u\nadd r0 r%u\n"
                         "sub r%u r%u\nmul r0 r%u\nxor r0 r%u\nret\n",
                         x, a, y, b, x, a, b, a, b, a);
        check(n > 0 && (size_t)n < sizeof source - pos, "squares IR overflow");
        pos += (size_t)n;
        want += 5 + (a < 5 ? 5 : 6) + (b < 5 ? 5 : 6) + 3 * 3 + 4 + 1;
    }
    exercise(want);
    returns(((uint64_t)x * x - (uint64_t)y * y) ^ y, lines / 8);
}

/* Square three registers in place before the two subtractions. The
   independent result 2xy includes wraparound in the full-width case. */
static void cross_term(uint32_t x, uint32_t y) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 10; ++i) {
        unsigned a = 1 + i % 7, b = 1 + (i + 1 + i / 7 % 6) % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nmov r%u %u\nadd r0 r%u\nmul r0 r0\n"
                         "mul r%u r%u\nmul r%u r%u\nsub r0 r%u\nsub r0 r%u\nret\n",
                         x, a, y, b, x, a, a, a, b, b, a, b);
        check(n > 0 && (size_t)n < sizeof source - pos, "cross term IR overflow");
        pos += (size_t)n;
        want += 5 + (a < 5 ? 5 : 6) + (b < 5 ? 5 : 6) + 3 * 3 + 3 * 4 + 1;
    }
    exercise(want);
    returns(UINT64_C(2) * x * y, lines / 10);
}

/* Reuse the common factor as a destination only after the first
   product reads it. The third input stays live across both products. */
static void distribute(uint32_t x, uint32_t y, uint32_t z) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 8; ++i) {
        unsigned a = 1 + i % 7, b = 1 + (i + 1 + i / 7 % 6) % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nmov r%u %u\nmul r0 r%u\n"
                         "mul r%u r%u\nadd r0 r%u\nsub r0 r%u\nret\n",
                         x, a, y, b, z, a, a, b, a, b);
        check(n > 0 && (size_t)n < sizeof source - pos, "distributed IR overflow");
        pos += (size_t)n;
        want += 5 + (a < 5 ? 5 : 6) + (b < 5 ? 5 : 6) + 2 * 4 + 2 * 3 + 1;
    }
    exercise(want);
    returns(((uint64_t)x + z) * y - z, lines / 8);
}

/* Both source registers stay live across two rounds of a polynomial
   evaluation. Vary their order and register banks independently. */
static void horner(uint32_t x, uint32_t y, uint32_t z) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 8; ++i) {
        unsigned a = 1 + i % 7, b = 1 + (i + 1 + i / 7 % 6) % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nmov r%u %u\nmul r0 r%u\n"
                         "add r0 r%u\nmul r0 r%u\nadd r0 r%u\nret\n",
                         x, a, y, b, z, a, b, a, b);
        check(n > 0 && (size_t)n < sizeof source - pos, "polynomial IR overflow");
        pos += (size_t)n;
        want += 5 + (a < 5 ? 5 : 6) + (b < 5 ? 5 : 6) + 2 * 4 + 2 * 3 + 1;
    }
    exercise(want);
    returns(((uint64_t)x * y + z) * y + z, lines / 8);
}

/* After computing d = x - y, reuse the register for y to form d + z.
   Multiply by d - z and check against the difference of the squares,
   including unsigned wraparound. */
static void factors(uint32_t x, uint32_t y, uint32_t z) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 10; ++i) {
        unsigned a = 1 + i % 7, b = 1 + (i + 1 + i / 7 % 6) % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nsub r0 r%u\nmov r%u %u\nmov r%u %u\n"
                         "add r%u r0\nsub r0 r%u\nmul r0 r%u\nxor r0 r%u\nret\n",
                         x, a, y, a, b, z, a, z, a, b, a, b);
        check(n > 0 && (size_t)n < sizeof source - pos, "factor IR overflow");
        pos += (size_t)n;
        want += 5 + 2 * (a < 5 ? 5 : 6) + (b < 5 ? 5 : 6) + 4 * 3 + 4 + 1;
    }
    exercise(want);
    uint64_t d = (uint64_t)x - y;
    returns((d * d - (uint64_t)z * z) ^ z, lines / 10);
}

/* Read the same mask before and after multiplying it in place.
   Both products must use the original third operand. */
static void masked_products(uint32_t x, uint32_t mask, uint32_t z) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 8; ++i) {
        unsigned a = 1 + i % 7, b = 1 + (i + 1 + i / 7 % 6) % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nmov r%u %u\nxor r0 r%u\n"
                         "mul r0 r%u\nmul r%u r%u\nxor r0 r%u\nret\n",
                         x, a, mask, b, z, a, b, a, b, a);
        check(n > 0 && (size_t)n < sizeof source - pos, "masked IR overflow");
        pos += (size_t)n;
        want += 5 + (a < 5 ? 5 : 6) + (b < 5 ? 5 : 6) + 2 * 4 + 2 * 3 + 1;
    }
    exercise(want);
    returns(((uint64_t)(x ^ mask) * z) ^ ((uint64_t)mask * z), lines / 8);
}

/* Restore x from x - y before computing (x + y) * (x - y).
   Overwrite y with z and compare with the difference of squares. */
static void restore(uint32_t x, uint32_t y, uint32_t z) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 10; ++i) {
        unsigned a = 1 + i % 7, b = 1 + (i + 1 + i / 7 % 6) % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nsub r0 r%u\nmov r%u %u\nadd r%u r0\n"
                         "add r%u r%u\nmul r0 r%u\nmov r%u %u\nadd r0 r%u\nret\n",
                         x, a, y, a, b, y, b, b, a, b, a, z, a);
        check(n > 0 && (size_t)n < sizeof source - pos, "restore IR overflow");
        pos += (size_t)n;
        want += 5 + 2 * (a < 5 ? 5 : 6) + (b < 5 ? 5 : 6) + 4 * 3 + 4 + 1;
    }
    exercise(want);
    returns((uint64_t)x * x - (uint64_t)y * y + z, lines / 10);
}

/* Square a sum and a difference independently. The original y must
   survive both self-products for the final subtraction. */
static void square_gap(uint32_t x, uint32_t y) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 10; ++i) {
        unsigned a = 1 + i % 7, b = 1 + (i + 1 + i / 7 % 6) % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nmov r%u %u\nadd r0 r%u\nsub r%u r%u\n"
                         "mul r0 r0\nmul r%u r%u\nsub r0 r%u\nsub r0 r%u\nret\n",
                         x, a, y, b, x, a, b, a, b, b, b, a);
        check(n > 0 && (size_t)n < sizeof source - pos, "square gap IR overflow");
        pos += (size_t)n;
        want += 5 + (a < 5 ? 5 : 6) + (b < 5 ? 5 : 6) + 4 * 3 + 2 * 4 + 1;
    }
    exercise(want);
    returns(UINT64_C(4) * x * y - y, lines / 10);
}

/* Recover xy by subtracting x squared from x(x+y). Both input
   registers are overwritten by their squares before the subtraction. */
static void isolate_product(uint32_t x, uint32_t y) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 10; ++i) {
        unsigned a = 1 + i % 7, b = 1 + (i + 1 + i / 7 % 6) % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nmov r%u %u\nadd r0 r%u\nmul r0 r%u\n"
                         "mul r%u r%u\nmul r%u r%u\nsub r0 r%u\nadd r0 r%u\nret\n",
                         x, a, x, b, y, b, a, a, a, b, b, a, b);
        check(n > 0 && (size_t)n < sizeof source - pos, "isolated product IR overflow");
        pos += (size_t)n;
        want += 5 + (a < 5 ? 5 : 6) + (b < 5 ? 5 : 6) + 3 * 3 + 3 * 4 + 1;
    }
    exercise(want);
    returns(((uint64_t)x + y) * y, lines / 10);
}

/* Keep the sum and XOR live in different registers. Undo the sum
   after the first product so the second uses the original operands. */
static void xor_product(uint32_t x, uint32_t y) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 10; ++i) {
        unsigned a = 1 + i % 7, b = 1 + (i + 1 + i / 7 % 6) % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nmov r%u %u\nxor r0 r%u\nadd r%u r%u\n"
                         "mul r0 r%u\nsub r%u r%u\nmul r%u r%u\nsub r0 r%u\nret\n",
                         x, a, x, b, y, b, a, b, a, a, b, a, b, a);
        check(n > 0 && (size_t)n < sizeof source - pos, "xor product IR overflow");
        pos += (size_t)n;
        want += 5 + (a < 5 ? 5 : 6) + (b < 5 ? 5 : 6) + 4 * 3 + 2 * 4 + 1;
    }
    exercise(want);
    returns((x ^ y) * ((uint64_t)x + y) - (uint64_t)x * y, lines / 10);
}

/* Double one register and square another, using each as both source
   and destination. Both aliases must survive a cross-register product. */
static void double_square(uint32_t x, uint32_t y) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 10; ++i) {
        unsigned a = 1 + i % 7, b = 1 + (i + 1 + i / 7 % 6) % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nmov r%u %u\nsub r0 r%u\nadd r%u r%u\n"
                         "mul r%u r%u\nmul r0 r%u\nxor r0 r%u\nadd r0 r%u\nret\n",
                         x, a, y, b, x, a, a, a, b, b, a, b, a);
        check(n > 0 && (size_t)n < sizeof source - pos, "double square IR overflow");
        pos += (size_t)n;
        want += 5 + (a < 5 ? 5 : 6) + (b < 5 ? 5 : 6) + 4 * 3 + 2 * 4 + 1;
    }
    exercise(want);
    uint64_t twice = 2 * (uint64_t)y, square = (uint64_t)x * x;
    returns((((uint64_t)x - y) * twice ^ square) + twice, lines / 10);
}

/* Read the same value into two different registers, then diverge.
   The product needs the old operand, but the self-multiply needs
   the difference. Exercise every ordered pair of non-result registers. */
static void split_operands(uint32_t x, uint32_t y) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 10; ++i) {
        unsigned a = 1 + i % 7, b = 1 + (i + 1 + i / 7 % 6) % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nmov r%u %u\nmul r%u r%u\nsub r%u r0\n"
                         "xor r0 r%u\nmul r%u r%u\nsub r0 r%u\nxor r0 r%u\nret\n",
                         x, a, y, b, y, a, b, b, a, b, b, b, b);
        check(n > 0 && (size_t)n < sizeof source - pos, "split operands IR overflow");
        pos += (size_t)n;
        want += 5 + (a < 5 ? 5 : 6) + (b < 5 ? 5 : 6) + 4 * 3 + 2 * 4 + 1;
    }
    exercise(want);
    uint64_t delta = (uint64_t)y - x, square = delta * delta;
    returns(((x ^ ((uint64_t)y * y)) - square) ^ square, lines / 10);
}

/* Form a difference of squares using separate copies of x. Add
   the square of y twice to produce the sum modulo 2^64. */
static void sum_of_squares(uint32_t x, uint32_t y) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 10; ++i) {
        unsigned a = 1 + i % 7, b = 1 + (i + 1 + i / 7 % 6) % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nmov r%u %u\nadd r0 r%u\nsub r%u r%u\n"
                         "mul r0 r%u\nmul r%u r%u\nadd r0 r%u\nadd r0 r%u\nret\n",
                         x, a, x, b, y, b, a, b, a, b, b, b, b);
        check(n > 0 && (size_t)n < sizeof source - pos, "sum of squares IR overflow");
        pos += (size_t)n;
        want += 5 + (a < 5 ? 5 : 6) + (b < 5 ? 5 : 6) + 4 * 3 + 2 * 4 + 1;
    }
    exercise(want);
    returns((uint64_t)x * x + (uint64_t)y * y, lines / 10);
}

/* Interleave two multiply chains while keeping both original
   operands live. The difference wraps modulo 2^64. */
static void cube_difference(uint32_t x, uint32_t y) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 10; ++i) {
        unsigned a = 1 + i % 7, b = 1 + (i + 1) % 7, c = 1 + (i + 4) % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nmov r%u %u\nmov r%u %u\nmul r0 r%u\n"
                         "mul r%u r%u\nmul r0 r%u\nmul r%u r%u\nsub r0 r%u\nret\n",
                         x, a, x, b, y, c, y, a, b, c, a, b, c, b);
        check(n > 0 && (size_t)n < sizeof source - pos, "cube difference IR overflow");
        pos += (size_t)n;
        want += 5 + (a < 5 ? 5 : 6) + (b < 5 ? 5 : 6) + (c < 5 ? 5 : 6) + 4 * 4 + 3 + 1;
    }
    exercise(want);
    returns((uint64_t)x * x * x - (uint64_t)y * y * y, lines / 10);
}

/* Reuse the first square's source only after the other operand
   has been consumed. The two chains give x*x*y - y*y*x, checked
   separately as a factored expression modulo 2^64. */
static void product_gap(uint32_t x, uint32_t y) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 10; ++i) {
        unsigned a = 1 + i % 7, b = 1 + (i + 2) % 7, c = 1 + (i + 5) % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nmov r%u %u\nmov r%u %u\nmul r0 r%u\n"
                         "mul r0 r%u\nmul r%u r%u\nmul r%u r%u\nsub r0 r%u\nret\n",
                         x, a, x, b, y, c, y, a, b, b, c, b, a, b);
        check(n > 0 && (size_t)n < sizeof source - pos, "product gap IR overflow");
        pos += (size_t)n;
        want += 5 + (a < 5 ? 5 : 6) + (b < 5 ? 5 : 6) + (c < 5 ? 5 : 6) + 4 * 4 + 3 + 1;
    }
    exercise(want);
    returns((uint64_t)x * y * ((uint64_t)x - y), lines / 10);
}

/* Subtract the bitwise XOR from the sum and square the remainder
   in place. Check the result via twice the common set bits. */
static void carry_square(uint32_t x, uint32_t y) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 8; ++i) {
        unsigned a = 1 + i % 7, b = 1 + (i + 3) % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nmov r%u %u\nadd r0 r%u\n"
                         "xor r%u r%u\nsub r0 r%u\nmul r0 r0\nret\n",
                         x, a, y, b, x, a, b, a, b);
        check(n > 0 && (size_t)n < sizeof source - pos, "carry square IR overflow");
        pos += (size_t)n;
        want += 5 + (a < 5 ? 5 : 6) + (b < 5 ? 5 : 6) + 3 * 3 + 4 + 1;
    }
    exercise(want);
    uint64_t carry = 2 * (uint64_t)(x & y);
    returns(carry * carry, lines / 8);
}

/* Square the product and the bitwise difference in parallel chains.
   Each square aliases both operands. The last add joins the chains
   across different register banks as the register numbers rotate. */
static void sum_squares(uint32_t x, uint32_t y) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 10; ++i) {
        unsigned a = 1 + i % 7, b = 1 + (i + 3) % 7, c = 1 + (i + 6) % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nmov r%u %u\nmov r%u %u\nmul r0 r%u\n"
                         "xor r%u r%u\nmul r0 r0\nmul r%u r%u\nadd r0 r%u\nret\n",
                         x, a, y, b, x, c, y, a, b, c, b, b, b);
        check(n > 0 && (size_t)n < sizeof source - pos, "sum of squares IR overflow");
        pos += (size_t)n;
        want += 5 + (a < 5 ? 5 : 6) + (b < 5 ? 5 : 6) + (c < 5 ? 5 : 6) + 3 * 4 + 2 * 3 + 1;
    }
    exercise(want);
    uint64_t product = (uint64_t)x * y, bits = x ^ y;
    returns(product * product + bits * bits, lines / 10);
}

/* Reuse y to form the sum and difference before overwriting it
   with the cross term. Check the combined products using the
   expanded expression in unsigned arithmetic. */
static void mixed_product(uint32_t x, uint32_t y) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 10; ++i) {
        unsigned a = 1 + i % 7, b = 1 + (i + 1) % 7, c = 1 + (i + 4) % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nmov r%u %u\nmov r%u %u\nadd r0 r%u\n"
                         "sub r%u r%u\nmul r%u r%u\nmul r0 r%u\nadd r0 r%u\nret\n",
                         x, a, y, b, x, c, x, a, b, a, a, c, b, a);
        check(n > 0 && (size_t)n < sizeof source - pos, "mixed product IR overflow");
        pos += (size_t)n;
        want += 5 + (a < 5 ? 5 : 6) + (b < 5 ? 5 : 6) + (c < 5 ? 5 : 6) + 3 * 3 + 2 * 4 + 1;
    }
    exercise(want);
    returns((uint64_t)x * x + (uint64_t)y * x - (uint64_t)y * y, lines / 10);
}

/* Compute the XOR and sum in separate registers, multiply them,
   then subtract the square of the second argument. */
static void masked_sum(uint32_t x, uint32_t y) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 10; ++i) {
        unsigned a = 1 + i % 7, b = 1 + (i + 3) % 7, c = 1 + (i + 5) % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nmov r%u %u\nmov r%u %u\nxor r0 r%u\n"
                         "add r%u r%u\nmul r0 r%u\nmul r%u r%u\nsub r0 r%u\nret\n",
                         x, a, y, b, x, c, y, a, b, c, b, a, c, a);
        check(n > 0 && (size_t)n < sizeof source - pos, "masked sum IR overflow");
        pos += (size_t)n;
        want += 5 + (a < 5 ? 5 : 6) + (b < 5 ? 5 : 6) + (c < 5 ? 5 : 6) + 3 * 3 + 2 * 4 + 1;
    }
    exercise(want);
    returns((uint64_t)(x ^ y) * ((uint64_t)x + y) - (uint64_t)y * y, lines / 10);
}

/* XOR a possibly wrapped difference with the product, then scale by
   the sum. Keep both original inputs live until the last addition. */
static void mixed_difference(uint32_t x, uint32_t y) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 10; ++i) {
        unsigned a = 1 + i % 7, b = 1 + (i + 2) % 7, c = 1 + (i + 6) % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nmov r%u %u\nmov r%u %u\nsub r0 r%u\n"
                         "mul r%u r%u\nxor r0 r%u\nadd r%u r%u\nmul r0 r%u\nret\n",
                         x, a, y, b, y, c, x, a, b, c, b, a, c, a);
        check(n > 0 && (size_t)n < sizeof source - pos, "mixed difference IR overflow");
        pos += (size_t)n;
        want += 5 + (a < 5 ? 5 : 6) + (b < 5 ? 5 : 6) + (c < 5 ? 5 : 6) + 3 * 3 + 2 * 4 + 1;
    }
    exercise(want);
    uint64_t left = x, right = y;
    returns(((left - right) ^ (left * right)) * (left + right), lines / 10);
}

/* Use the same register as a source for the sum, XOR and product.
   The last subtraction can wrap even when both products fit. */
static void cross_product(uint32_t x, uint32_t y) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 10; ++i) {
        unsigned a = 1 + i % 7, b = 1 + (i + 4) % 7, c = 1 + (i + 5) % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nmov r%u %u\nmov r%u %u\nadd r0 r%u\n"
                         "xor r%u r%u\nmul r%u r%u\nmul r0 r%u\nsub r0 r%u\nret\n",
                         x, a, y, b, x, c, x, a, b, a, c, a, b, c);
        check(n > 0 && (size_t)n < sizeof source - pos, "cross product IR overflow");
        pos += (size_t)n;
        want += 5 + (a < 5 ? 5 : 6) + (b < 5 ? 5 : 6) + (c < 5 ? 5 : 6) + 3 * 3 + 2 * 4 + 1;
    }
    exercise(want);
    uint64_t left = x, right = y;
    returns((left + right) * (left ^ right) - left * right, lines / 10);
}

/* Overwrite the full-width product with a fresh immediate. Reuse
   that register in a subtraction to expose any stale high bits. */
static void reload(uint32_t x, uint32_t y) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 8; ++i) {
        unsigned a = 1 + i % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nmul r%u r0\nxor r0 r%u\n"
                         "mov r%u %u\nsub r%u r0\nmul r0 r%u\nret\n",
                         x, a, y, a, a, a, y, a, a);
        check(n > 0 && (size_t)n < sizeof source - pos, "reload IR overflow");
        pos += (size_t)n;
        want += 5 + 2 * (a < 5 ? 5 : 6) + 2 * 4 + 2 * 3 + 1;
    }
    exercise(want);
    uint64_t mixed = x ^ ((uint64_t)x * y);
    returns(mixed * (y - mixed), lines / 8);
}

/* Both the square and the doubling read their own destination.
   Subtract the doubled value from the live square before returning. */
static void square_difference(uint32_t x, uint32_t y) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 8; ++i) {
        unsigned a = 1 + i % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nsub r0 r%u\nmul r0 r0\n"
                         "xor r%u r0\nadd r%u r%u\nsub r0 r%u\nret\n",
                         x, a, y, a, a, a, a, a);
        check(n > 0 && (size_t)n < sizeof source - pos, "square IR overflow");
        pos += (size_t)n;
        want += 5 + (a < 5 ? 5 : 6) + 4 + 4 * 3 + 1;
    }
    exercise(want);
    uint64_t delta = (uint64_t)x - y, square = delta * delta;
    returns(square - 2 * (square ^ y), lines / 8);
}

/* Reverse the multiplication operands on the second product.
   Both destinations need their old value and the updated source. */
static void product_chain(uint32_t x, uint32_t y) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 8; ++i) {
        unsigned a = 1 + i % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nmul r%u r0\nadd r0 r%u\n"
                         "xor r%u r0\nmul r0 r%u\nsub r0 r%u\nret\n",
                         x, a, y, a, a, a, a, a);
        check(n > 0 && (size_t)n < sizeof source - pos, "product chain overflow");
        pos += (size_t)n;
        want += 5 + (a < 5 ? 5 : 6) + 2 * 4 + 3 * 3 + 1;
    }
    exercise(want);
    uint64_t product = (uint64_t)x * y, sum = product + x;
    returns((sum - 1) * (sum ^ product), lines / 8);
}

/* Alternate the destination register, then use the same product in
   both an addition and an XOR. The subtraction can wrap before MUL. */
static void difference_chain(uint32_t x, uint32_t y) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 8; ++i) {
        unsigned a = 1 + i % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nxor r%u r0\nsub r0 r%u\n"
                         "mul r%u r0\nadd r0 r%u\nxor r0 r%u\nret\n",
                         x, a, y, a, a, a, a, a);
        check(n > 0 && (size_t)n < sizeof source - pos, "difference chain overflow");
        pos += (size_t)n;
        want += 5 + (a < 5 ? 5 : 6) + 4 * 3 + 4 + 1;
    }
    exercise(want);
    uint64_t bits = x ^ y, delta = x - bits, product = bits * delta;
    returns((delta + product) ^ product, lines / 8);
}

/* Preserve the old factor for a multiply before squaring it in
   place. The two products may both wrap before the subtraction. */
static void shared_factor(uint32_t x, uint32_t y) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 8; ++i) {
        unsigned a = 1 + i % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nadd r0 r%u\nxor r%u r0\n"
                         "mul r0 r%u\nmul r%u r%u\nsub r0 r%u\nret\n",
                         x, a, y, a, a, a, a, a, a);
        check(n > 0 && (size_t)n < sizeof source - pos, "shared factor overflow");
        pos += (size_t)n;
        want += 5 + (a < 5 ? 5 : 6) + 3 * 3 + 2 * 4 + 1;
    }
    exercise(want);
    uint64_t sum = (uint64_t)x + y, factor = sum ^ y;
    returns(factor * (sum - factor), lines / 8);
}

/* Recover the XOR value by adding back the product just subtracted.
   The last multiply reads that restored factor from a different bank. */
static void restore_factor(uint32_t x, uint32_t y) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 8; ++i) {
        unsigned a = 1 + i % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nxor r0 r%u\nmul r%u r0\n"
                         "sub r0 r%u\nadd r%u r0\nmul r0 r%u\nret\n",
                         x, a, y, a, a, a, a, a);
        check(n > 0 && (size_t)n < sizeof source - pos, "factor recovery overflow");
        pos += (size_t)n;
        want += 5 + (a < 5 ? 5 : 6) + 3 * 3 + 2 * 4 + 1;
    }
    exercise(want);
    uint64_t factor = x ^ y;
    returns((factor - factor * y) * factor, lines / 8);
}

/* Keep a wrapped difference live across the XOR that supplies its
   multiplier. The product feeds both an arithmetic and a bitwise use. */
static void difference_product(uint32_t x, uint32_t y) {
    size_t pos = 0, want = 0;
    for (unsigned i = 0; i < lines / 8; ++i) {
        unsigned a = 1 + i % 7;
        int n = snprintf(source + pos, sizeof source - pos,
                         "mov r0 %u\nmov r%u %u\nsub r%u r0\nxor r0 r%u\n"
                         "mul r%u r0\nadd r0 r%u\nxor r0 r%u\nret\n",
                         x, a, y, a, a, a, a, a);
        check(n > 0 && (size_t)n < sizeof source - pos, "difference product overflow");
        pos += (size_t)n;
        want += 5 + (a < 5 ? 5 : 6) + 4 * 3 + 4 + 1;
    }
    exercise(want);
    uint64_t difference = (uint64_t)y - x;
    uint64_t mixed = x ^ difference, product = mixed * difference;
    returns((mixed + product) ^ product, lines / 8);
}

int main(int argc, char **argv) {
    if (argc == 3) {
        begin_cases(2, argv);
        malformed(argv[2]);
        return 0;
    }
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
    exercise(want);
    check(code[length - 1] == 0xc3, "missing final return");
    pressure();
    constants();
    products(0, 1);
    products(1, UINT32_MAX);
    products(0x80000001, 0x7fffffff);
    products(UINT32_MAX, UINT32_MAX);
    for (int i = 0; i < lines; ++i) memcpy(source + 4 * i, "ret\n", 4);
    source[4 * lines] = 0;
    exercise(lines);
    returns(0, lines);
    const char wide[] = "mov r7 4294967295\n";
    for (int i = 0; i < lines; ++i) memcpy(source + i * (sizeof wide - 1), wide, sizeof wide - 1);
    source[lines * (sizeof wide - 1)] = 0;
    exercise(sizeof code);
    for (unsigned i = 0; i < regs; ++i) at_capacity(i);
    self_operand("add", 2 * (uint64_t)UINT32_MAX);
    self_operand("sub", 0);
    self_operand("mul", (uint64_t)UINT32_MAX * UINT32_MAX);
    self_operand("xor", 0);
    overwrite(0);
    overwrite(INT32_MAX);
    overwrite(UINT32_C(1) << 31);
    overwrite(UINT32_MAX);
    for (unsigned i = 0; i < 8; ++i) dependencies(edges[i], edges[i + 1]);
    reversed_pair(1, UINT32_MAX);
    reversed_pair(UINT32_MAX, 0);
    reversed_pair(INT32_MAX, UINT32_C(1) << 31);
    reversed_pair(UINT32_C(1) << 31, INT32_MAX);
    swapped_pair(0, UINT32_MAX);
    swapped_pair(UINT32_MAX, 1);
    swapped_pair(INT32_MAX, UINT32_C(1) << 31);
    swapped_pair(UINT32_C(1) << 31, INT32_MAX);
    fork_join(1, 0, UINT32_MAX);
    fork_join(0, UINT32_MAX, 1);
    fork_join(UINT32_MAX, UINT32_MAX, UINT32_MAX);
    fork_join(UINT32_C(1) << 31, INT32_MAX, 65537);
    replace_product(0, UINT32_MAX, 1);
    replace_product(UINT32_MAX, 1, 0);
    replace_product(UINT32_MAX, UINT32_MAX, UINT32_MAX);
    replace_product(65537, UINT32_C(1) << 31, INT32_MAX);
    recover(0, 1, 0);
    recover(UINT32_MAX, UINT32_MAX, 1);
    recover(65537, UINT32_C(1) << 31, UINT32_MAX);
    recover(UINT32_C(1) << 31, 3, INT32_MAX);
    squares(0, UINT32_MAX);
    squares(UINT32_MAX, 65537);
    squares(INT32_MAX, UINT32_C(1) << 31);
    squares(UINT32_MAX, UINT32_MAX);
    cross_term(0, UINT32_MAX);
    cross_term(UINT32_MAX, 65537);
    cross_term(INT32_MAX, UINT32_C(1) << 31);
    cross_term(UINT32_MAX, UINT32_MAX);
    distribute(0, 1, UINT32_MAX);
    distribute(UINT32_MAX, 0, 1);
    distribute(INT32_MAX, UINT32_C(1) << 31, 65537);
    distribute(UINT32_MAX, UINT32_MAX, UINT32_MAX);
    horner(0, UINT32_MAX, 1);
    horner(UINT32_MAX, 0, UINT32_MAX);
    horner(UINT32_MAX, 65537, INT32_MAX);
    horner(65537, UINT32_MAX, UINT32_MAX);
    factors(0, 1, 2);
    factors(1, UINT32_MAX, 65537);
    factors(UINT32_MAX, 0, INT32_MAX);
    factors(UINT32_C(1) << 31, 65535, UINT32_MAX);
    masked_products(0, UINT32_MAX, 7);
    masked_products(UINT32_MAX, UINT32_MAX, UINT32_MAX);
    masked_products(65537, 1, UINT32_MAX);
    masked_products(UINT32_MAX, INT32_MAX, UINT32_C(1) << 31);
    restore(0, UINT32_MAX, 1);
    restore(UINT32_MAX, 0, UINT32_MAX);
    restore(INT32_MAX, UINT32_C(1) << 31, 65537);
    restore(UINT32_MAX, UINT32_MAX, 0);
    square_gap(0, UINT32_MAX);
    square_gap(UINT32_MAX, UINT32_MAX);
    square_gap(UINT32_C(1) << 31, 65537);
    square_gap(INT32_MAX, UINT32_C(2147483649));
    isolate_product(0, UINT32_MAX);
    isolate_product(UINT32_MAX, UINT32_MAX);
    isolate_product(UINT32_C(1) << 31, 65537);
    isolate_product(INT32_MAX, UINT32_C(2147483649));
    xor_product(0, UINT32_MAX);
    xor_product(UINT32_MAX, UINT32_MAX);
    xor_product(UINT32_C(1) << 31, 65537);
    xor_product(INT32_MAX, UINT32_C(2147483649));
    double_square(0, UINT32_MAX);
    double_square(UINT32_MAX, UINT32_MAX);
    double_square(UINT32_C(1) << 31, 65537);
    double_square(INT32_MAX, UINT32_C(2147483649));
    split_operands(0, UINT32_MAX);
    split_operands(UINT32_MAX, 0);
    split_operands(UINT32_C(1) << 31, UINT32_MAX);
    split_operands(65537, 65535);
    sum_of_squares(0, UINT32_MAX);
    sum_of_squares(UINT32_MAX, UINT32_MAX);
    sum_of_squares(INT32_MAX, UINT32_C(1) << 31);
    sum_of_squares(65537, 65535);
    cube_difference(0, UINT32_MAX);
    cube_difference(UINT32_MAX, UINT32_MAX);
    cube_difference(UINT32_C(1) << 31, INT32_MAX);
    cube_difference(65537, 65535);
    product_gap(UINT32_MAX, 1);
    product_gap(65535, 65537);
    product_gap(INT32_MAX, UINT32_C(1) << 31);
    product_gap(UINT32_MAX, UINT32_MAX);
    carry_square(UINT32_MAX, 1);
    carry_square(65535, 65536);
    carry_square(INT32_MAX, UINT32_MAX);
    carry_square(UINT32_MAX, UINT32_MAX);
    sum_squares(0, UINT32_MAX);
    sum_squares(65535, 65537);
    sum_squares(UINT32_C(1) << 31, INT32_MAX);
    sum_squares(UINT32_MAX, UINT32_MAX);
    mixed_product(0, UINT32_MAX);
    mixed_product(65537, 65535);
    mixed_product(INT32_MAX, UINT32_C(1) << 31);
    mixed_product(UINT32_MAX, UINT32_MAX);
    masked_sum(0, UINT32_MAX);
    masked_sum(65537, 65535);
    masked_sum(INT32_MAX, UINT32_C(1) << 31);
    masked_sum(UINT32_MAX, UINT32_MAX);
    mixed_difference(0, UINT32_MAX);
    mixed_difference(65537, 65535);
    mixed_difference(INT32_MAX, UINT32_C(1) << 31);
    mixed_difference(UINT32_MAX, UINT32_MAX);
    cross_product(0, UINT32_MAX);
    cross_product(65537, 65535);
    cross_product(INT32_MAX, UINT32_C(1) << 31);
    cross_product(UINT32_MAX, UINT32_MAX);
    reload(0, UINT32_MAX);
    reload(65537, 65535);
    reload(INT32_MAX, UINT32_C(1) << 31);
    reload(UINT32_MAX, UINT32_MAX);
    square_difference(0, UINT32_MAX);
    square_difference(65537, 65535);
    square_difference(INT32_MAX, UINT32_C(1) << 31);
    square_difference(UINT32_MAX, UINT32_MAX);
    product_chain(1, UINT32_MAX);
    product_chain(65537, 65535);
    product_chain(INT32_MAX, UINT32_C(1) << 31);
    product_chain(UINT32_MAX, UINT32_MAX);
    difference_chain(0, UINT32_MAX);
    difference_chain(65537, 65535);
    difference_chain(INT32_MAX, UINT32_C(1) << 31);
    difference_chain(UINT32_MAX, UINT32_MAX);
    shared_factor(1, UINT32_MAX);
    shared_factor(65537, 65535);
    shared_factor(INT32_MAX, UINT32_C(1) << 31);
    shared_factor(UINT32_MAX, UINT32_MAX);
    restore_factor(UINT32_MAX, 1);
    restore_factor(65535, 65536);
    restore_factor(UINT32_C(1) << 31, INT32_MAX);
    restore_factor(0, UINT32_MAX);
    difference_product(1, 0);
    difference_product(UINT32_MAX, INT32_MAX);
    difference_product(UINT32_C(1) << 31, UINT32_MAX);
    difference_product(65537, 65535);
    finish_cases();
}
