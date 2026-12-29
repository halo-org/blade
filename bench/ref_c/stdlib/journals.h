#ifndef BLADE_REF_JOURNALS_H
#define BLADE_REF_JOURNALS_H

#include "reference.h"

struct journal {
    uint8_t data[129];
    unsigned capacity, head, used;
    uint64_t first, next;
    int overwrite;
};

struct log_event {
    uint64_t seq, tick;
    uint32_t actor;
    uint16_t kind;
    uint8_t size, payload[32];
};

int journal_push(struct journal *q, uint16_t kind, uint32_t actor, uint64_t tick,
                 const uint8_t *p, unsigned size);
int journal_decode(const uint8_t *wire, size_t n, struct log_event *out);
int journal_pop(struct journal *q, struct log_event *out);

#endif
