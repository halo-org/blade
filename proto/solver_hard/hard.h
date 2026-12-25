#ifndef HARD_H
#define HARD_H

#include "quant.h"
#include <stdio.h>

enum { VALID = 50, MUTANTS = 25, TOTAL = VALID + MUTANTS };

// For every selector and every 64-page map satisfying the two masks,
// the population of ((map | set) & ~clear) must change by delta.
typedef struct {
    uint64_t vacant, occupied, set, clear;
    int delta;
} Effect;
typedef struct { unsigned n; Effect cases[64]; } Population;
typedef struct {
    unsigned selector;
    uint64_t before;
    int8_t contribution[64][64];
} CountCert;

typedef struct {
    enum { GROUND, QUANTIFIED, COUNT } tag;
    union { VC vc; Problem quant; Population pop; };
} Goal;
typedef struct {
    unsigned affine;
    uint64_t coeff[CAP][3];
    Certificate cert;
    CountCert count;
} Proof;

void build(Goal *g, int index);
int prove(const Goal *g, Proof *p);
bool verify(const Goal *g, const Proof *p);
bool transfer(FILE *f, const Goal *g, Proof *p, bool write);
const char *label(int index);

#endif
