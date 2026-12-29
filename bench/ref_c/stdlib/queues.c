#include "queues.h"

/* Compact a flat sequence on removal. There is no circular offset. */
size_t enqueue(struct fifo *q, const uint8_t *src, size_t n) {
    size_t space = q->capacity - q->count;
    if (n > space) n = space;
    memcpy(q->data+q->count, src, n);
    q->count += n;
    return n;
}

size_t discard(struct fifo *q, uint8_t *dst, uint64_t n) {
    size_t take = n > q->count ? q->count : (size_t)n;
    if (dst) memcpy(dst, q->data, take);
    q->count -= take;
    memmove(q->data, q->data+take, q->count);
    return take;
}

unsigned inspect(const struct fifo *q, size_t index) {
    return index < q->count ? q->data[index] : 256;
}

uint64_t sat_add(uint64_t now, uint64_t delay) {
    uint64_t sum = now + delay;
    return sum < now ? UINT64_MAX : sum;
}

/* A stable insertion order replaces heap slots. Tickets are opaque. */
uint64_t book(struct agenda *a, uint64_t due, uint64_t tag) {
    if (a->count == 64) return 0;
    size_t i = a->count++;
    while (i && a->tasks[i-1].deadline > due) {
        a->tasks[i] = a->tasks[i-1];
        --i;
    }
    a->tasks[i] = (struct reminder){due, tag, ++a->serial};
    return a->serial;
}

int agenda_cancel(struct agenda *a, uint64_t ticket) {
    for (size_t i = 0; i < a->count; ++i) {
        if (a->tasks[i].ticket != ticket) continue;
        --a->count;
        memmove(a->tasks+i, a->tasks+i+1, (a->count-i)*sizeof *a->tasks);
        return 1;
    }
    return 0;
}

struct reminder agenda_first(const struct agenda *a) {
    return a->count ? a->tasks[0] : (struct reminder){0};
}

struct reminder poll_due(struct agenda *a, uint64_t now) {
    struct reminder next = agenda_first(a);
    if (next.deadline > now) return (struct reminder){0};
    if (next.ticket) agenda_cancel(a, next.ticket);
    return next;
}
