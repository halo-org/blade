#define _POSIX_C_SOURCE 200809L
#include "indices.h"
#include "../timer.h"

enum bit_op { limits, repeat, rotate, holes };
enum sort_op { window, plateau, halves };
enum search_op { prefix, high, offset };
enum range_op { closed, values, keys };

static uint64_t bits(enum bit_op op) {
    uint64_t words[16] = {0}, h = 1;
    if (op == holes) memset(words, 255, sizeof words);
    for (size_t i = 0; i < 8192; ++i) {
        size_t bit = i*73 % 1024;
        if (op == limits) {
            size_t n = i%17, pos = (64*n+1023+i%3)%1024;
            h = fold(h, replace_bit(words, n, pos, 1));
            h = fold(h, read_bit(words, n, pos));
            h = fold(h, replace_bit(words, n, 64*n, 1));
            h = fold(h, replace_bit(words, n, pos, 0));
        } else if (op == repeat) {
            int set = (i/1024)%2 == 0;
            h = fold(h, replace_bit(words, 16, bit, set));
            h = fold(h, replace_bit(words, 16, bit, set));
            h = fold(h, read_bit(words, 16, bit));
        } else if (op == rotate) {
            h = fold(h, replace_bit(words, 16, bit, 1));
            h = fold(h, replace_bit(words, 16, (bit+67)%1024, 0));
            h = fold(h, cardinality(words, 16));
        } else {
            size_t other = (bit+511)%1024;
            check(replace_bit(words, 16, bit, 0) && replace_bit(words, 16, other, 0), "clear pair");
            h = fold(h, first_free(words, 16));
            check(replace_bit(words, 16, bit, 1), "first restore");
            h = fold(h, first_free(words, 16));
            check(replace_bit(words, 16, other, 1), "second restore");
        }
    }
    return h;
}

static uint64_t orders(enum sort_op op) {
    uint64_t wide[128], h = 1;
    uint32_t small[128];
    for (size_t i = 0; i < 512; ++i) {
        size_t n = op == window ? 31*i%129 : 128;
        if (op == halves) {
            for (size_t j = 0; j < n; ++j)
                wide[j] = ((uint64_t)(j%2) << 63) | ((i+j)%128);
            qsort(wide, n, sizeof *wide, order64);
            for (size_t j = 0; j < n; ++j) h = fold(h, wide[j]);
        } else {
            for (size_t j = 0; j < n; ++j) {
                uint32_t key = 71*j + i;
                small[j] = op == window ? key%97 : key%13 ? 77 : key;
            }
            qsort(small, n, sizeof *small, order32);
            for (size_t j = 0; j < n; ++j) h = fold(h, small[j]);
        }
    }
    return h;
}

static uint64_t searches(enum search_op op) {
    uint64_t wide[256], h = 1;
    uint32_t small[256];
    for (size_t j = 0; j < 256; ++j) {
        wide[j] = UINT64_MAX - 510 + 2*j;
        small[j] = 0x7fffffc0u + 2*(j/4);
    }
    for (size_t i = 0; i < 8192; ++i) {
        size_t start = i%129;
        uint32_t key = 0x7fffffc0u + 71*i%131;
        if (op == offset)
            h = fold(h, first_equal(wide+start, 128, UINT64_MAX - (i*73)%515));
        else h = fold(h, first_equal32(small, op == high ? 256 : i%257, key));
    }
    return h;
}

static uint64_t ranges(enum range_op op) {
    struct tree t;
    struct entry out[64];
    tree_init(&t);
    for (size_t j = 0; j < 128; ++j) {
        uint64_t key = 2*(37*j%128);
        check(tree_insert(&t, (struct entry){key, 1000+j}), "range input");
    }
    uint64_t h = 1;
    for (size_t i = 0; i < 2048; ++i) {
        uint64_t lo = 73*i%259;
        uint64_t hi = op == closed ? lo + i%41 : 255;
        size_t cap = op == closed ? 64 : op == keys ? 37*i%65 : i%33;
        size_t n = tree_range(&t, lo, hi, out, cap);
        h = fold(h, n);
        for (size_t j = 0; j < n; ++j) h = fold(fold(h, out[j].key), out[j].value);
    }
    return h;
}

void bench_indices(void) {
    uint64_t start;
    start = now_ns();
    measure("bitmap-limits", 8192, start, bits(limits), 0xf54d0c730be05288);
    start = now_ns();
    measure("bitmap-repeat", 8192, start, bits(repeat), 0xf9234387137c5001);
    start = now_ns();
    measure("bitmap-rotate", 8192, start, bits(rotate), 0xbd0d0a696656ad86);
    start = now_ns();
    measure("bitmap-two-holes", 8192, start, bits(holes), 0xcf2184afa141ca01);
    start = now_ns();
    measure("sort-u32-window", 512, start, orders(window), 0x13f0364bfdcfe574);
    start = now_ns();
    measure("sort-u32-plateau", 512, start, orders(plateau), 0xda2a5f49c1fd5e42);
    start = now_ns();
    measure("sort-u64-halves", 512, start, orders(halves), 0x545fae1ff3b0001);
    start = now_ns();
    measure("search-u32-prefix", 8192, start, searches(prefix), 0xb994ba0215e0737);
    start = now_ns();
    measure("search-u32-high", 8192, start, searches(high), 0xdb8d2246a3eccc51);
    start = now_ns();
    measure("search-u64-window", 8192, start, searches(offset), 0x4a578105553c605b);
    start = now_ns();
    measure("btree-closed-range", 2048, start, ranges(closed), 0x2a728e917e585981);
    start = now_ns();
    measure("btree-short-values", 2048, start, ranges(values), 0x897832a194f4f7f1);
    start = now_ns();
    measure("btree-short-keys", 2048, start, ranges(keys), 0xe4672df7cff5bf5d);
}
