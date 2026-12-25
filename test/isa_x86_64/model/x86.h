#ifndef BLADE_X86_H
#define BLADE_X86_H

#include <stddef.h>
#include <stdint.h>

enum X86Reg {
    RAX, RCX, RDX, RBX, RSP, RBP, RSI, RDI,
    R8, R9, R10, R11, R12, R13, R14, R15
};
enum X86Flag {
    CF = 1, PF = 4, AF = 16, ZF = 64, SF = 128, DF = 1024, OF = 2048,
    STATUS = CF | PF | AF | ZF | SF | OF
};
enum { PAGE = 4096, READ = 1, WRITE = 2, EXEC = 4, MAPPED = 8 };
enum X86Result { STEP, HALT, PAGE_FAULT, GENERAL_PROTECTION, INVALID, DIVIDE_ERROR, UNSUPPORTED };

/* One opcode per mnemonic family, independent of width, condition or encoding. */
enum X86Op {
    MOV, MOVZX, MOVSX, LEA, ADD, OR, ADC, SBB, AND, SUB, XOR, CMP, TEST,
    NOT, NEG, MUL, IMUL, DIV, IDIV, ROL, ROR, SHL, SHR, SAR, SETCC, CMOVCC,
    JMP, JCC, CALL, RET, PUSH, POP, SYSCALL, NOP, INC, DEC,
    XCHG, LODS, STOS, MOVS, CMPS,
    MOVDQU, PADDD, PADDQ, PXOR, PAND, POR, PCMPEQB, PMOVMSKB,
    VMOVDQU, VPADDD, VPADDQ, VPXOR, VPAND, VPOR, VPCMPEQB, VPMOVMSKB,
    ADDPS, MULPS, VADDPS, VMULPS,
    MOVD, VMOVD, PMADDWD, VPMADDWD, PSHUFD, VPSHUFD, VPMULLD, VEXTRACTI128,
    VZEROUPPER, OP_COUNT
};

typedef union {
    uint8_t b[32];
    int16_t w[16];
    uint32_t d[8];
    uint64_t q[4];
} Vector;

typedef struct {
    uint64_t gpr[16], rip, rflags;
    Vector ymm[16];                     /* XMM aliases the low 16 bytes. */
    uint32_t mxcsr;
} Cpu;

/* A closed, deterministic Linux environment, not a host syscall proxy. */
#ifndef X86_FILE_CAPACITY
#define X86_FILE_CAPACITY 8192
#endif
enum { FILES = 16, FDS = 32, PATH_SIZE = 128, CAPACITY = X86_FILE_CAPACITY };
typedef struct {
    char path[PATH_SIZE];
    uint8_t bytes[CAPACITY];
    unsigned size;
} File;
typedef struct {
    File *file;
    unsigned offset, flags;
} Fd;
typedef struct {
    File files[FILES];
    Fd fds[FDS];
    uint64_t heap, brk;
    int exited;
    uint8_t status;
} Linux;

typedef struct {
    Cpu cpu;
    unsigned defined;                  /* Defined arithmetic flags in rflags. */
    uint64_t base;
    size_t size;
    uint8_t *memory, *permissions;      /* Caller-owned, one tag per 4 KiB. */
    Linux os;
    /* Optional byte-level policy beyond the page permissions, including
       instruction fetches. Return zero to fault the attempted access. */
    int (*allow)(uint64_t address, size_t bytes, unsigned access);
    unsigned undefined_reads; /* Sticky mask of consumed undefined flags. */
} X86;

/* base, size and heap must be page-aligned. All pages start unmapped. */
int x86_init(X86 *x, uint64_t base, size_t size, uint8_t *memory,
             uint8_t *permissions, uint64_t heap);
void *x86_ptr(X86 *x, uint64_t address, size_t bytes, unsigned access);
enum X86Result x86_step(X86 *x, enum X86Op *executed);
enum X86Result x86_syscall(X86 *x);
uint32_t binary32(uint32_t a, uint32_t b, int multiply, uint32_t *mxcsr);

#endif
