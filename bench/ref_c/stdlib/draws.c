#include "draws.h"

uint64_t draw(uint64_t *state, uint64_t low, uint64_t high) {
    uint64_t bits = random64(state);
    if (!low && high == UINT64_MAX) return bits;
    return low + bits % (high - low + 1);
}

/* For intervals crossing zero, count up to zero in unsigned arithmetic.
   Convert only offsets that fit in a signed word. */
int64_t draw_signed(uint64_t *state, int64_t low, int64_t high) {
    uint64_t offset = draw(state, 0, (uint64_t)high - (uint64_t)low);
    if (low < 0 && offset >= -(uint64_t)low) return (int64_t)(offset + (uint64_t)low);
    return low + (int64_t)offset;
}

void draw_bytes(uint64_t *state, uint8_t *out, size_t n) {
    for (size_t i = 0; i < n; ++i) out[i] = random64(state);
}

size_t draw_slice(uint64_t *state, uint8_t *out, size_t n, size_t min) {
    size_t count = draw(state, min, n);
    draw_bytes(state, out, count);
    return count;
}

void draw_range(uint64_t *state, uint64_t *out, size_t n, uint64_t low, uint64_t high) {
    for (size_t i = 0; i < n; ++i) out[i] = draw(state, low, high);
}

static int compare(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

void draw_sorted(uint64_t *state, uint64_t *out, size_t n, uint64_t high) {
    draw_range(state, out, n, 0, high);
    qsort(out, n, sizeof *out, compare);
}

void draw_actions(uint64_t *state, uint64_t *out, size_t n, unsigned kinds, uint8_t max_arg) {
    for (size_t i = 0; i < n; ++i) {
        uint64_t arg = draw(state, 0, max_arg);
        uint64_t kind = draw(state, 0, kinds-1);
        out[i] = kind * (max_arg+1) + arg;
    }
}
