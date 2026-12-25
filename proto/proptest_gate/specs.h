#ifndef BLADE_GATE_SPECS_H
#define BLADE_GATE_SPECS_H
#include "gate.h"

bool bind_sort(const char *source, size_t length, Property *ordered, Property *permuted);
Observation shipping(const Sample *x, bool mutant);
Observation add_flags(const Sample *x, bool mutant);
Observation shift_flags(const Sample *x, bool mutant);
#endif
