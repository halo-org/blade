#ifndef BLADE_A64_H
#define BLADE_A64_H

#include <stddef.h>
#include <stdint.h>

/* ARMv8-A A64, little endian. Register 31 denotes SP in base addresses,
 * immediate add/sub inputs and non-flag-setting immediate add/sub
 * destinations. Other GPR uses of 31 denote XZR. Vector
 * registers 0..31 are distinct. K is a byte displacement for branches
 * and memory accesses, a literal for MOVZ/MOVK and immediate arithmetic. */
enum Op {
    MOVZ, MOVK, ADD, SUB, ADDS, SUBS, MUL, UDIV, SDIV, AND, ORR, EOR,
    LSL, LSR, ASR, CMP, CSEL, ADDI, SUBI, ADDSI, SUBSI, CMPI, ADR,
    LDR, STR, LDRB, STRB, B, BCOND, BL, RET, SVC,
    VADD4S, VSUB4S, VMUL4S, VAND16B, VORR16B, VEOR16B, LDRQ, STRQ,
    OP_COUNT
};
enum Cond { EQ, NE, CS, CC, MI, PL, VS, VC, HI, LS, GE, LT, GT, LE, AL, NV };
typedef struct {
    enum Op op;
    unsigned d, n, m;
    int32_t k;
    unsigned shift, cond;
} Insn;

enum { BASE = 0x400000, HEADER = 120, PAGE = 4096, MEMORY = 16*PAGE,
       STACK = 4*PAGE, IO = 4096 };

uint32_t encode(Insn i); /* 0 for invalid operands */
int decode(uint32_t word, Insn *i);
size_t emit_elf(uint8_t *out, size_t cap, const Insn *text, size_t count,
                const uint8_t *rodata, size_t len);

static inline uint64_t get_le(const uint8_t *p, unsigned n) {
    uint64_t v = 0;
    for (unsigned i = 0; i < n; ++i) v |= (uint64_t)p[i] << (8*i);
    return v;
}
static inline void put_le(uint8_t *p, unsigned n, uint64_t v) {
    for (unsigned i = 0; i < n; ++i) p[i] = (uint8_t)(v >> (8*i));
}

/* A bounded Linux process: RX image, anonymous RW mappings, RW stack.
 * map_end and image_end are offsets within mem, not guest addresses. */
typedef struct {
    uint64_t x[31], sp, pc;
    uint8_t nzcv, v[32][16], mem[MEMORY];
    size_t image_end, map_end;
    uint8_t in[IO], out[IO], err[IO];
    size_t in_len, in_pos, out_len, err_len;
    int halted;
    uint8_t status;
} Cpu;

enum Result { NEXT, EXITED, BAD_WORD, BAD_ADDR, BAD_PC, LIMIT };
int load_elf(Cpu *c, const uint8_t *file, size_t size);
enum Result step(Cpu *c, uint32_t word);
enum Result run(Cpu *c, uint64_t fuel);
#endif
