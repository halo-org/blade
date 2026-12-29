#ifndef BLADE_REF_QUEUES_H
#define BLADE_REF_QUEUES_H

#include "reference.h"

struct fifo { uint8_t data[37]; size_t count, capacity; };
size_t enqueue(struct fifo *q, const uint8_t *src, size_t n);
size_t discard(struct fifo *q, uint8_t *dst, uint64_t n);
unsigned inspect(const struct fifo *q, size_t index);

struct reminder { uint64_t deadline, tag, ticket; };
struct agenda { struct reminder tasks[64]; size_t count; uint64_t serial; };
uint64_t sat_add(uint64_t now, uint64_t delay);
uint64_t book(struct agenda *a, uint64_t due, uint64_t tag);
int agenda_cancel(struct agenda *a, uint64_t ticket);
struct reminder agenda_first(const struct agenda *a);
struct reminder poll_due(struct agenda *a, uint64_t now);

#endif
