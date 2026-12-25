#ifndef BLADE_TRUST_H
#define BLADE_TRUST_H
#include "digest.h"

enum { MAX_ELF=16<<20, MAX_BUNDLE=16<<20, MAX_SIDE=4<<20, MAX_SEG=64, MAX_PART=24576 };
enum Class { FUNCTION, START, SYSCALL, FFI, INLINE, MMIO, HEADER, PADDING };
typedef struct { const uint8_t *p; size_t n; } Slice;
typedef struct { uint64_t offset, va, size; Digest sha; } Segment;
typedef struct { uint64_t va; uint32_t size; unsigned kind; Slice name; } Region;
typedef struct {
    Digest isa, elf, root;
    unsigned segments, parts, axioms, axiom_bytes, covered;
    Segment rx[MAX_SEG];
    Region regions[MAX_PART];
    size_t size;
    uint8_t bytes[MAX_SIDE];
} Trust;

/* The sidecar must come from a trusted source. A root pin authenticates
   it independently when transport or local storage is untrusted. */
const char *build(Trust *t, Slice elf, Slice bundle);
const char *verify(Trust *t, Slice elf, Slice bundle, Slice sidecar, const Digest *pin);
#endif
