#ifndef BLADE_X86_DECODE_H
#define BLADE_X86_DECODE_H

#include "x86.h"

typedef struct {
    enum { REG, HIGH, MEM, REL, IMM } kind;
    uint64_t value;
} Arg;

typedef struct {
    X86 *x;
    const uint8_t *fetch;
    unsigned available;
    unsigned length, rex, prefix, vex, vvvv, vector_bytes;
    enum X86Result fault;
    enum X86Op op;
    Arg dst, src;
    unsigned bits, src_bits, cc, factors;
    uint64_t extra;
} Decode;

/* Read-only inspection of one instruction with resolved effective addresses.
   A successful decode does not imply a successful memory access or step. */
enum X86Result x86_decode(X86 *x, Decode *decoded);

#endif
