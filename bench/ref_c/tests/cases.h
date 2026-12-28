#ifndef BLADE_REF_C_CASES_H
#define BLADE_REF_C_CASES_H

#include "../bench.h"

/* No arguments: standalone C assertions. With a path: also send the very
   same inputs to a regular file and the expected native bytes to stdout.
   Both programs run locally, so arrays use the host representation. */
static FILE *fixtures;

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

static inline void finish_cases(void) {
    if (fixtures) {
        check(fclose(fixtures) == 0, "close fixture file");
        check(fflush(stdout) == 0, "flush results");
    }
}

#endif
