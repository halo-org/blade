#include "pulsequeue.h"
#include "pulses.h"

uint64_t pulsequeue_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    unsigned arrivals[32], head = 0, tail = 0, peak = 0, idle = 0;
    for (unsigned t = 0; t < n; ++t) {
        if (bits[t]) {
            arrivals[tail++] = t;
            if (tail-head > peak) peak = tail-head;
        } else if (head < tail) {
            h = fold(h, t-arrivals[head++]);
        } else ++idle;
    }
    for (; head < tail; ++head) h = fold(h, n);
    return fold(fold(h, peak), idle);
}
