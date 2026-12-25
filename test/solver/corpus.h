#ifndef BLADE_CORPUS_H
#define BLADE_CORPUS_H
#include "blade.h"
enum { SYSTEMS = 100, MIXED = 20, VALID = SYSTEMS + MIXED + 45, INVALID = SYSTEMS + MIXED + 15 };
void build(VC *v, int id, bool bug);
#endif
