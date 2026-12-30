#include "pulsebalance.h"
#include "pulses.h"

uint64_t pulsebalance_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    unsigned best = 0, finish = 0;
    for (unsigned end = 0; end < n; ++end) {
        unsigned count = 0, length = 0;
        int balance = 0;
        for (unsigned j = end+1; j; --j) {
            balance += bits[j-1] ? 1 : -1;
            if (!balance) {
                ++count;
                length = end+2-j;
            }
        }
        if (length > best) {
            best = length;
            finish = end;
        }
        h = fold(fold(h, count), length);
    }
    return fold(h, finish);
}
