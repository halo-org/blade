#ifndef BATCH_CORPUS_H
#define BATCH_CORPUS_H
#include "goals.h"
#include "digest.h"

enum { FUNCTIONS=500, PER_FUNCTION=20, TOTAL=FUNCTIONS*PER_FUNCTION };
typedef struct {
    uint32_t width, precondition;
    Request goal[PER_FUNCTION];
} Function;
typedef struct { Function fn[FUNCTIONS]; } Program;

void generate(Program *p, int edits);
Digest function_key(const Program *p, unsigned id);
#endif
