#ifndef BATCH_GOALS_H
#define BATCH_GOALS_H
#include <stdint.h>
#include <stdbool.h>

/* Canonical, fully parameterized obligations; no source positions or IDs. */
enum Family { SLICE, INCREMENT, SHIFT, ALIGN, COPY, FAMILIES, WEAKEN = 128 };
typedef struct { uint32_t family, width, arg; } Request;

typedef struct {
    int n, nt, nh, nz;
    const void *gate, *term;
    const int *hyp;
} Rows;
/* Views into thread-local storage expire on the next call. */
Rows statement(Request q);
bool has_counterexample(Request q);
const int *prove(Request q, unsigned *length);
bool verify(Request q, const int *trace, unsigned length);
#endif
