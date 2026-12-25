#ifndef BLADE_MACHINE_VERIFY_H
#define BLADE_MACHINE_VERIFY_H
#include <stddef.h>
#include <stdint.h>
#include "digest.h"

enum { MAX_FILE = 4*1024*1024, MAX_PH = 64, MAX_MANIFEST = 1024*1024 };
enum Mark { AXIOM_DATA, VERIFIED, AXIOM_SEED };
typedef struct { uint64_t off, va, size; Digest hash; } Segment;
typedef struct {
    const uint8_t *data;
    size_t length;
    Digest hash;
    uint64_t entry;
    unsigned count;
    Segment rx[MAX_PH];
    uint8_t mark[MAX_FILE];
} Image;
int parse(Image *img, const uint8_t *p, size_t n);
const Segment *segment(const Image *img, uint64_t pc);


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
Proof verify(Image *img, const Policy *policy);
int seed_proof(Image *img, Proof *out);
static inline int certified(Proof p) { return p.error == VALID && p.leak == PUBLIC; }
#endif
