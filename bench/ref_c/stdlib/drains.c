#include "drains.h"

/* A linear FIFO has no wrap cursor. Shift unread bytes to the front
   after each read, leaving the unread suffix of the output untouched. */
uint64_t drain_bytes(uint64_t h, unsigned seed, unsigned capacity, unsigned take) {
    uint8_t queue[127], dst[65];
    memset(dst, 0xa5, sizeof dst);
    unsigned size = 0;
    for (unsigned i = 0; i < 32; ++i) {
        unsigned off = (seed+7*i) % 64, n = (seed+17*i) % 66;
        if (n > capacity-size) n = capacity-size;
        for (unsigned j = 0; j < n; ++j) queue[size++] = (uint8_t)(seed+31*(off+j));
        unsigned index = (seed+3*i) % (size+1);
        h = fold(fold(h, n), index == size ? 256 : queue[index]);
        unsigned request = (seed+i) % 4 ? take : 0;
        unsigned got = size < request ? size : request;
        memcpy(dst, queue, got);
        size -= got;
        memmove(queue, queue+got, size);
        h = fold(h, got);
        for (unsigned j = 0; j < take; ++j) h = fold(h, dst[j]);
        if ((seed+i) % 13 == 0) {
            h = fold(h, size);
            size = 0;
        }
        h = fold(h, size);
    }
    for (unsigned i = 0; i < size; ++i) h = fold(h, queue[i]);
    return fold(h, 256);
}
