#ifndef BLADE_TVAL_EXAMPLES
#define BLADE_TVAL_EXAMPLES
#include "mir.h"
/* Structured layout belongs to the compiler, not the validator. */
typedef struct { unsigned prefix[BLOCKS][6], depth[BLOCKS]; } Layout;
typedef struct {
    size_t n, row[ROWS], term[BLOCKS];
    uint8_t data[BINARY];
} Binary;
enum { EXAMPLES=12 };
void compile(const Mir *, const Layout *, Binary *);
const char *example(unsigned id, Mir *, Layout *);
#endif
