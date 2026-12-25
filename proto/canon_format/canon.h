#ifndef CANON_H
#define CANON_H
#include "s1.h"

/* Reuse the repository's generated S1 recognizer and cached flat widths. */
typedef struct {
    char *text;
    size_t size, cap;
    unsigned visits, scanned;
} Output;
bool canonical(Tree *, Output *);

enum Issue { OK, UNUSED, UNUSED_IMPORT, SHADOW, DEAD, CONVERSION, IGNORED,
             PRECEDENCE, STYLE, EXHAUSTIVE, PROSE, CLASS_COUNT, INVALID_IR };
extern const char *const rules[];
/* Scalar, first-order S1 profile. Unsupported constructs fail closed. */
enum Issue verify(const Tree *);
#endif
