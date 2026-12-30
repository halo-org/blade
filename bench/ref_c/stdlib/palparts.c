#include "palparts.h"

/* Expand around successive letter and gap centers. Every partition of
   the prefix preceding a palindrome uses only earlier centers. */
uint64_t palparts_sample(uint64_t h, unsigned seed, unsigned n, unsigned kinds) {
    check(seed < 64 && n && n <= 40 && kinds && kinds <= 256, "partition limits");
    unsigned data[40], best[41] = {0};
    uint64_t ways[41] = {1};
    for (unsigned i = 0; i < n; ++i) {
        data[i] = (17*seed + 5*i + (7*i*i + 3*i*seed + 1)%61)%kinds;
        h = fold(h, data[i]);
        best[i + 1] = n + 1;
    }
    for (unsigned center = 0; center < 2*n - 1; ++center) {
        unsigned left = center/2, right = (center + 1)/2;
        while (right < n && data[left] == data[right]) {
            unsigned cost = best[left] + 1, end = right + 1;
            if (cost < best[end]) {
                best[end] = cost;
                ways[end] = ways[left];
            } else if (cost == best[end]) {
                ways[end] += ways[left];
            }
            if (!left) break;
            --left;
            ++right;
        }
    }
    for (unsigned i = 1; i <= n; ++i) h = fold(fold(h, best[i]), ways[i]);
    return h;
}
