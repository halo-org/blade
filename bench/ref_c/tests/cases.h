#ifndef BLADE_REF_C_CASES_H
#define BLADE_REF_C_CASES_H

#include "../bench.h"

/* No arguments: standalone C assertions. With a path: also send the very
   same inputs to a regular file and the expected native bytes to stdout.
   Both programs run locally, so arrays use the host representation. */
static FILE *fixtures;
static unsigned completed;

static inline void begin_cases(int argc, char **argv) {
    check(argc == 1 || argc == 2, "expected at most one fixture file");
    if (argc == 2) {
        fixtures = fopen(argv[1], "wb");
        check(fixtures != NULL, "open fixture file");
    }
}

static inline void feed(const void *data, size_t bytes) {
    if (fixtures) check(fwrite(data, 1, bytes, fixtures) == bytes, "write fixture");
}

static inline void observe(const void *data, size_t bytes) {
    if (fixtures) check(fwrite(data, 1, bytes, stdout) == bytes, "write result");
}

/* Count complete input/result records, not fields, bytes or assertions.
   Malformed-input fixtures never complete a record. */
static inline void complete(const void *data, size_t bytes) {
    observe(data, bytes);
    ++completed;
}

static inline void finish_cases(void) {
    if (fixtures) {
        check(fclose(fixtures) == 0, "close fixture file");
        check(fflush(stdout) == 0, "flush results");
        if (completed) fprintf(stderr, "%u\n", completed);
    }
}

#endif
