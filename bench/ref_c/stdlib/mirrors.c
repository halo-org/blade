#include "mirrors.h"

/* Grow even and odd spans from the center until either end mismatches. */
uint64_t mirrors_sample(uint64_t h, unsigned seed, unsigned n, unsigned kinds) {
    check(seed < 64 && n && n <= 48 && kinds && kinds <= 256, "mirror limits");
    uint8_t data[48];
    unsigned counts[48] = {0}, longest[48] = {0}, total = 0;
    for (unsigned i = 0; i < n; ++i) {
        data[i] = (uint8_t)(127 + (23*seed + 13*i + (seed*i + i*i)%43)%kinds);
        h = fold(h, data[i]);
    }
    for (unsigned center = 1; center < n; ++center) {
        for (unsigned odd = 0; odd < 2; ++odd) {
            unsigned left = center, right = center + odd;
            while (left && right < n && data[left-1] == data[right]) {
                --left;
                ++right;
                ++counts[left];
                ++total;
                if (longest[left] < right-left) longest[left] = right-left;
            }
        }
    }
    for (unsigned i = 0; i < n; ++i) h = fold(fold(h, counts[i]), longest[i]);
    return fold(h, total);
}
