#ifndef BLADE_MACHINE_VERIFY_H
#define BLADE_MACHINE_VERIFY_H
#include <stddef.h>
#include <stdint.h>

/* Policies use x86 register numbering and half-open virtual address ranges.
   Caller data regions are disjoint from the private stack. Initial registers
   not marked known are unconstrained. RSP points to the top of a fresh stack. */
enum { AX, CX, DX, BX, SP, BP, SI, DI, R8, R9, R10, R11, R12, R13, R14, R15 };
typedef struct { uint64_t lo, hi; } Region;
typedef struct {
    uint16_t secret, known;
    uint64_t value[16];
    const Region *regions;
    size_t count;
} Policy;
enum Failure { VALID, BAD_ELF, BAD_POLICY, UNSUPPORTED, OUTSIDE_TEXT, DYNAMIC_STACK,
               UNBALANCED, RECURSION, BACK_EDGE, UNKNOWN_TARGET, BAD_STORE,
               LIMIT, INEXACT };
enum Leak { PUBLIC, SECRET_BRANCH, SECRET_INDIRECT, SECRET_ADDRESS, SECRET_DIV };
typedef struct {
    enum Failure error;
    enum Leak leak;
    uint64_t error_pc, leak_pc;
    unsigned peak, instructions, paths;
} Proof;
/* Entry is ELF e_entry. Only VALID with PUBLIC certifies both properties.
   Peak counts live stack bytes below entry RSP including call return slots.
   Assumes defined, nonfaulting execution; this checks explicit branch,
   indirect-control, memory-address and integer-division data dependencies,
   not memory validity, termination or other timing effects. */
Proof verify_elf(const unsigned char *image, size_t len, const Policy *policy);
static inline int certified(Proof p) { return p.error == VALID && p.leak == PUBLIC; }
#endif
