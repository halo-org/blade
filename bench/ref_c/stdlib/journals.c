#include "journals.h"

static void store(uint8_t *dst, uint64_t x, unsigned width) {
    while (width--) {
        *dst++ = x;
        x >>= 8;
    }
}

static uint64_t load(const uint8_t *src, unsigned width) {
    uint64_t x = 0;
    while (width) x = (x<<8) | src[--width];
    return x;
}

/* Keep the logical queue contiguous. The head coordinate is observable
   but never used to address a byte in this implementation. */
static void discard(struct journal *q) {
    unsigned n = 32+q->data[30];
    q->used -= n;
    memmove(q->data, q->data+n, q->used);
    q->head = (q->head+n)%q->capacity;
    ++q->first;
}

int journal_push(struct journal *q, uint16_t kind, uint32_t actor, uint64_t tick,
                 const uint8_t *p, unsigned size) {
    if (size > 32 || q->next == UINT64_MAX) return 0;
    if (q->capacity < 64 || q->capacity > sizeof q->data) return 0;
    while (q->used+32+size > q->capacity) {
        if (!q->overwrite) return 0;
        discard(q);
    }
    uint8_t *frame = q->data+q->used;
    store(frame+8, q->next++, 8);
    store(frame+16, tick, 8);
    store(frame+24, actor, 4);
    store(frame+28, kind, 2);
    frame[30] = size;
    frame[31] = 1;
    if (size) memcpy(frame+32, p, size);
    store(frame, fnv1a64(frame+8, 24+size), 8);
    q->used += 32+size;
    return 1;
}

int journal_decode(const uint8_t *wire, size_t n, struct log_event *out) {
    if (n < 32 || n > 64 || wire[31] != 1 || wire[30] != n-32) return 0;
    if (load(wire, 8) != fnv1a64(wire+8, n-8)) return 0;
    uint64_t seq = load(wire+8, 8);
    if (seq == UINT64_MAX) return 0;
    *out = (struct log_event){seq, load(wire+16, 8), load(wire+24, 4),
                              load(wire+28, 2), wire[30], {0}};
    memcpy(out->payload, wire+32, n-32);
    return 1;
}

int journal_pop(struct journal *q, struct log_event *out) {
    if (!q->used) return 0;
    if (!journal_decode(q->data, 32+q->data[30], out)) return 0;
    discard(q);
    return 1;
}
