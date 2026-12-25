#ifndef BLADE_EXAMPLES_H
#define BLADE_EXAMPLES_H

#include "link.h"

/* Each example returns status 42 on Linux x86-64. */
void example(Module modules[3], bool include_dead);
void thousand(Module modules[3]);
void run(const char *file, const uint8_t *image, size_t length);

#endif
