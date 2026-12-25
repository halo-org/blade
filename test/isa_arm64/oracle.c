/* Independent mnemonic spellings. Compare bit patterns against the
 * AArch64 integrated assembler; no AArch64 toolchain in the emitter. */
#include "a64.h"
#include <stdio.h>

static const struct { Insn i; const char *assembly; } cases[] = {
    {{MOVZ, 9, .k=0x8001, .shift=48}, "movz x9,#0x8001,lsl #48"},
    {{MOVK, 12, .k=0xffff, .shift=16}, "movk x12,#65535,lsl #16"},
    {{ADD, 2, 5, 7, .k=0}, "add x2,x5,x7"},
    {{SUB, 7, 31, 13, .k=0}, "sub x7,xzr,x13"},
    {{ADDS, 8, 7, 9, .k=0}, "adds x8,x7,x9"},
    {{SUBS, 29, 2, 1, .k=0}, "subs x29,x2,x1"},
    {{MUL, 13, 12, 11, .k=0}, "mul x13,x12,x11"},
    {{UDIV, 1, 10, 11, .k=0}, "udiv x1,x10,x11"},
    {{SDIV, 19, 20, 21, .k=0}, "sdiv x19,x20,x21"},
    {{AND, 16, 17, 18, .k=0}, "and x16,x17,x18"},
    {{ORR, 1, 2, 3, .k=0}, "orr x1,x2,x3"},
    {{EOR, 30, 29, 28, .k=0}, "eor x30,x29,x28"},
    {{LSL, 6, 12, 8, .k=0}, "lsl x6,x12,x8"},
    {{LSR, 7, 12, 9, .k=0}, "lsr x7,x12,x9"},
    {{ASR, 8, 12, 10, .k=0}, "asr x8,x12,x10"},
    {{CMP, .n=7, .m=17}, "cmp x7,x17"},
    {{CSEL, 11, 21, 19, .cond=GE}, "csel x11,x21,x19,ge"},
    {{ADDI, 31, 31, .k=16}, "add sp,sp,#16"},
    {{SUBI, 6, 31, .k=4095}, "sub x6,sp,#4095"},
    {{ADDSI, 1, 3, .k=7}, "adds x1,x3,#7"},
    {{SUBSI, 3, 7, .k=256}, "subs x3,x7,#256"},
    {{CMPI, .n=4, .k=8}, "cmp x4,#8"},
    {{ADR, 1, .k=-37}, "adr x1,.-37"},
    {{LDR, 15, 31, .k=32760}, "ldr x15,[sp,#32760]"},
    {{STR, 31, 9, .k=8}, "str xzr,[x9,#8]"},
    {{LDRB, 30, 2, .k=7}, "ldrb w30,[x2,#7]"},
    {{STRB, 11, 3, .k=4095}, "strb w11,[x3,#4095]"},
    {{B, .k=-16}, "b .-16"},
    {{BCOND, .k=-40, .cond=LE}, "b.le .-40"},
    {{BL, .k=28}, "bl .+28"},
    {{RET, .n=30}, "ret"},
    {{SVC, .k=0}, "svc #0"},
    {{VADD4S, 31, 7, 11, .k=0}, "add v31.4s,v7.4s,v11.4s"},
    {{VSUB4S, 1, 2, 3, .k=0}, "sub v1.4s,v2.4s,v3.4s"},
    {{VMUL4S, 4, 5, 6, .k=0}, "mul v4.4s,v5.4s,v6.4s"},
    {{VAND16B, 7, 8, 9, .k=0}, "and v7.16b,v8.16b,v9.16b"},
    {{VORR16B, 10, 9, 8, .k=0}, "orr v10.16b,v9.16b,v8.16b"},
    {{VEOR16B, 11, 10, 9, .k=0}, "eor v11.16b,v10.16b,v9.16b"},
    {{LDRQ, 31, 1, .k=65520}, "ldr q31,[x1,#65520]"},
    {{STRQ, 0, 31, .k=32}, "str q0,[sp,#32]"}
};

int main(void) {
    _Static_assert(sizeof(cases)/sizeof(cases[0]) == OP_COUNT, "one oracle per form");
    puts(".text");
    for (int j = 0; j < OP_COUNT; ++j) puts(cases[j].assembly);
    puts(".section .expected,\"a\"");
    for (int j = 0; j < OP_COUNT; ++j) {
        Insn decoded;
        uint32_t word = encode(cases[j].i);
        if (cases[j].i.op != (enum Op)j || !word || !decode(word, &decoded)
            || decoded.op != cases[j].i.op || encode(decoded) != word) return 1;
        printf(".word 0x%08x\n", word);
    }
    return 0;
}
