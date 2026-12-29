#ifndef STDLIB_SETTINGS_H
#define STDLIB_SETTINGS_H

#include "reference.h"

struct option_row {
    char *section, *key, *text;
    uint64_t bits;
    unsigned kind;
};
struct options {
    char source[128];
    struct option_row rows[8];
    size_t count, used;
};
size_t option_index(const struct options *table, const char *section, const char *key);
unsigned read_options(struct options *table, const char *input, size_t n,
                      size_t slots, size_t bytes);

#endif
