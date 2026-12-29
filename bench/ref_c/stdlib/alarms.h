#ifndef BLADE_REF_ALARMS_H
#define BLADE_REF_ALARMS_H

#include "queues.h"

struct virtual_time { uint64_t tick; };
uint64_t jump_to(struct virtual_time *c, uint64_t target);
uint64_t elapse(struct virtual_time *c, uint64_t delta);
uint64_t alarm_after(struct agenda *a, const struct virtual_time *c, uint64_t delay, uint64_t tag);

#endif
