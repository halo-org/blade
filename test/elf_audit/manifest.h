#ifndef BLADE_AUDIT_MANIFEST_H
#define BLADE_AUDIT_MANIFEST_H
#include "verify.h"

/* Little-endian BLAUDIT1: length, entry, full SHA-256, secret mask,
   secret range count, stack peak, RX count, secret ranges. Each segment
   carries offset, VA, size, SHA-256, then (tag:u8, length:u32) runs until
   its exact size is exhausted. AXIOM_DATA covers everything outside the
   reachable instruction stream, including headers and unused padding.
   Compare the whole canonical byte stream;
   a manifest supplied by the caller never controls proof traversal. */
typedef struct {
    unsigned used, checked, assumed;
    uint8_t bytes[MAX_MANIFEST];
} Manifest;
size_t run_end(const Image *img, size_t begin, size_t limit);
int record(Manifest *m, const Image *img, const Policy *policy, Proof proof);
#endif
