#include "pumps.h"

/* A single flat queue. Transferring from writer to ring only changes
   the boundary between the ready prefix and the pending suffix. */
uint64_t transfer_tick(uint64_t h, struct pump_queue *c, size_t writer, size_t ring,
                       const uint8_t *input, size_t n, size_t demand) {
    if (n > writer - c->pending) n = writer - c->pending;
    memcpy(c->data + c->ready + c->pending, input, n);
    c->pending += n;
    size_t moved = ring - c->ready;
    if (moved > c->pending) moved = c->pending;
    c->ready += moved;
    c->pending -= moved;
    size_t taken = demand < c->ready ? demand : c->ready;
    h = fold(fold(fold(h, n), moved), taken);
    for (size_t i = 0; i < taken; ++i) h = fold(h, c->data[i]);
    c->ready -= taken;
    memmove(c->data, c->data + taken, c->ready + c->pending);
    return h;
}
