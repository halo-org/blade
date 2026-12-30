#include "pulserain.h"
#include "pulses.h"

uint64_t pulserain_sample(uint64_t h, unsigned seed, unsigned n, unsigned level) {
    unsigned bits[32];
    h = pulses(h, bits, seed, n, level);
    int height[33] = {0};
    for (unsigned end = 1; end <= n; ++end) {
        height[end] = height[end-1] + (bits[end-1] ? 1 : -1);
        unsigned left = 0, right = end;
        int level = height[left] < height[right] ? height[left] : height[right];
        unsigned volume = 0;
        while (left < right) {
            int low = height[left] < height[right] ? height[left++] : height[right--];
            if (low > level) level = low;
            volume += (unsigned)(level - low);
        }
        h = fold(h, volume);
    }
    return h;
}
