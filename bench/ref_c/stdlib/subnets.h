#ifndef BLADE_REF_SUBNETS_H
#define BLADE_REF_SUBNETS_H

#include "wire.h"

int covers(struct address subnet, struct address peer);
size_t print_network(struct address input, uint8_t *out, size_t capacity);
struct policy { struct route entries[16]; size_t count, capacity; };
int install(struct policy *p, struct address prefix, unsigned value);
struct route resolve(const struct policy *p, struct address peer);

#endif
