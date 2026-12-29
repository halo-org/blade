#include "resends.h"

enum action { READ, WRITE, CLOSED, MALFORMED, RESET };

static uint64_t plan(uint64_t h, enum action action, unsigned taken,
                     unsigned from, unsigned end, const uint8_t *wire) {
    h = fold(fold(fold(fold(h, action), taken), from), end);
    if (action == WRITE)
        for (unsigned i = from; i < end; ++i) h = fold(h, wire[i]);
    return h;
}

/* Each scenario has two frames and a known terminal state. A full
   acknowledgement after EOF drains the reply before closing the stream. */
uint64_t resend_frame(uint64_t h, unsigned seed, unsigned width, unsigned mode) {
    uint8_t wire[66];
    unsigned n = width+1, cut = seed % n, sent = (seed*17+5) % n;
    wire[0] = (uint8_t)width;
    for (unsigned i = 1; i < n; ++i) wire[i] = (uint8_t)(seed+43*i);
    wire[n] = 1;
    wire[n+1] = (uint8_t)(seed ^ 165);
    h = plan(h, READ, cut, cut, cut ? n : 1, wire);
    h = plan(h, WRITE, n-cut, 0, n, wire);
    h = plan(h, WRITE, 0, sent, n, wire);
    /* Neither the next header nor a zero-byte write advances the cursor. */
    for (unsigned i = 0; i < 2; ++i) h = plan(h, WRITE, 0, sent, n, wire);
    if (mode == 3) h = plan(h, RESET, 0, 0, 0, wire);
    else h = plan(h, WRITE, 0, sent, n, wire);
    if (mode == 0) {
        h = plan(h, READ, 0, 0, 1, wire);
        h = plan(h, WRITE, 2, 0, 2, wire+n);
        return plan(h, READ, 0, 0, 1, wire);
    }
    enum action last = mode == 1 ? MALFORMED : mode == 2 ? CLOSED : RESET;
    for (unsigned i = 0; i < 3; ++i) h = plan(h, last, 0, 0, 0, wire);
    return h;
}
