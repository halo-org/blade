#ifndef BLADE_NATIVE_AUDIT_H
#define BLADE_NATIVE_AUDIT_H
#include "verify.h"

/* A separate structural contract for the native compiler ABI. This is not
   a path feasibility proof, a constant-time verdict or a manifest. */
typedef struct {
    unsigned frames, calls, branches, instructions, compact, entry, pc;
    uint64_t peak;
} Native;
int audit_native(const Image *img, Native *out);
#endif
