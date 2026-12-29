#include "debits.h"

/* DATA charges both windows for the entire frame payload, including
   padding. A stream error still consumes connection credit and leaves
   the parser available for a reset on a different stream. */
uint64_t debits_sample(uint64_t h, unsigned seed, uint64_t size, uint64_t mode) {
    size_t pad = seed % size;
    size_t count = size-1-pad;
    size_t cut = seed % (size+9);
    h = fold(fold(h, cut), size+9-cut);
    h = fold(fold(h, 1), count);
    h = fold(h, pad);
    for (unsigned i = 1; i <= count; ++i) h = fold(h, (uint8_t)(seed+17*i));
    for (unsigned i = 0; i < pad; ++i) h = fold(h, 0);
    uint64_t spare = mode == 3 ? seed+1 : 0;
    uint64_t conn = mode == 0 ? size-1 : spare;
    uint64_t stream = mode < 2 ? size-mode : spare;
    h = fold(fold(h, mode < 2 ? 3 : 0), mode == 1);
    h = fold(fold(h, conn), stream);
    if (mode == 0) return fold(fold(fold(h, 0), 1), 3);
    return fold(fold(fold(h, 13), 3), 0);
}
