#include "alarms.h"

uint64_t jump_to(struct virtual_time *c, uint64_t target) {
    if (target > c->tick) c->tick = target;
    return c->tick;
}

uint64_t elapse(struct virtual_time *c, uint64_t delta) {
    c->tick = sat_add(c->tick, delta);
    return c->tick;
}

uint64_t alarm_after(struct agenda *a, const struct virtual_time *c, uint64_t delay, uint64_t tag) {
    return book(a, sat_add(c->tick, delay), tag);
}
