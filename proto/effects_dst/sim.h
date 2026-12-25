#ifndef SIM_H
#define SIM_H

#include <stdint.h>
#include <stdbool.h>

enum Actor { WRITER = 1, FLUSHER, REBOOT };
enum Fault { IO_ERROR = 1, DROP = 2, OOM = 4 };
enum { STEPS = 64 };

typedef struct { uint32_t actor, ticks, faults, value; } Choice;
typedef struct { unsigned count; Choice steps[STEPS]; } Schedule;

/* 0 means pass. A shrink must preserve the original nonzero finding. */
typedef unsigned (*Property)(const Schedule *s, void *context);

void generate(uint64_t seed, Schedule *s);
bool discover(Property property, void *context, uint64_t limit,
              uint64_t *seed, Schedule *witness);
void shrink(Property property, void *context, Schedule *witness);

#endif
