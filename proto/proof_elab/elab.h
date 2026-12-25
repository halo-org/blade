#ifndef BLADE_PROOF_ELAB_H
#define BLADE_PROOF_ELAB_H
#include "kernel.h"

typedef struct { unsigned tokens, bytes; } Stats;
typedef struct { uint8_t data[MAX_PROOF]; size_t n; } Proof;
int elaborate(const char *script, Proof *out, Stats *stats);
#endif
