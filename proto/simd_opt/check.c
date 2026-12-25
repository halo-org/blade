#include "kernels.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static uint32_t random_word(void) {
    static uint32_t x = 8102741;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return x;
}

// Each slice ends exactly at an inaccessible page, including empty slices.
static uint8_t *guard(size_t page) {
    uint8_t *p = mmap(NULL, page * 2, PROT_READ | PROT_WRITE,
                      MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(p != MAP_FAILED && mprotect(p + page, page, PROT_NONE) == 0);
    return p + page;
}

static void check_bytes(const Backend *k, uint8_t *a, uint8_t *b) {
    for (size_t n = 0; n <= 519; ++n) {
        uint8_t *x = a - n, *y = b - n;
        uint8_t key = random_word();
        x[-1] = y[-1] = 117;
        for (size_t i = 0; i < n; ++i) {
            x[i] = random_word();
            if (x[i] == key) x[i]++;
        }
        assert(k->scan(x, n, key) == n);
        // Growing suffix of matches tests priority, every mask bit and tail.
        for (size_t pos = n; pos > 0; --pos) {
            x[pos - 1] = key;
            assert(k->scan(x, n, key) == gcc_scan(x, n, key));
        }
        for (size_t i = 0; i < n; ++i) x[i] = random_word();
        k->copy(y, x, n);
        assert(!memcmp(x, y, n) && y[-1] == 117);
        k->fill(y, n, key);
        for (size_t i = 0; i < n; ++i) assert(y[i] == key);
        assert(y[-1] == 117);
    }
}

static void check_dot(const Backend *k, uint8_t *a, uint8_t *b) {
    for (size_t n = 0; n <= 519; ++n) {
        float *x = (float *)a - n, *y = (float *)b - n;
        for (size_t i = 0; i < n; ++i) {
            x[i] = (float)(int32_t)random_word() * 0x1p-30f;
            y[i] = (float)(int32_t)random_word() * 0x1p-31f;
        }
        float want = k->reference_dot(x, y, n), got = k->dot(x, y, n);
        assert(!memcmp(&want, &got, sizeof got));
        if (n) {
            x[n / 2] = INFINITY;
            y[n / 2] = 0;
            assert(isnan(k->dot(x, y, n)));
        }
    }
}

static void check_blocks(const Backend *k, uint8_t *a, uint8_t *b) {
    // RFC 8439 section 2.3.2, in little-endian words.
    const uint32_t input[16] = {
        0x61707865,0x3320646e,0x79622d32,0x6b206574,
        0x03020100,0x07060504,0x0b0a0908,0x0f0e0d0c,
        0x13121110,0x17161514,0x1b1a1918,0x1f1e1d1c,
        0x00000001,0x09000000,0x4a000000,0x00000000
    };
    const uint32_t output[16] = {
        0xe4e7f110,0x15593bd1,0x1fdd0f50,0xc47120a3,
        0xc7f4d1c7,0x0368c033,0x9aaa2204,0x4e6cd4c3,
        0x466482d2,0x09aa9f07,0x05d7c214,0xa2028bd9,
        0xd19c12b5,0xb94e16de,0xe883d0cb,0x4e3c50a2
    };
    for (size_t n = 0; n <= 31; ++n) {
        uint32_t *x = (uint32_t *)a - n * 16, *y = (uint32_t *)b - n * 16;
        x[-1] = 73;
        for (size_t i = 0; i < 16 * n; ++i) x[i] = random_word();
        if (n) memcpy(x, input, 64);
        memcpy(y, x, n * 64);
        gcc_chacha20(y, n);
        k->block(x, n);
        assert(x[-1] == 73 && !memcmp(x, y, n * 64));
        if (n) assert(!memcmp(x, output, 64));
    }
}

int main(void) {
    assert(__builtin_cpu_supports("avx2") && __builtin_cpu_supports("fma"));
    size_t page = (size_t)sysconf(_SC_PAGESIZE);
    assert(page >= 4096);
    uint8_t *a = guard(page), *b = guard(page);
    for (size_t i = 0; i < sizeof backends / sizeof *backends; i++) {
        const Backend *k = &backends[i];
        check_bytes(k, a, b);
        check_dot(k, a, b);
        check_blocks(k, a, b);
        printf("%s: native guard-page, differential and RFC checks passed\n", k->name);
    }
    assert(!munmap(a - page, page * 2) && !munmap(b - page, page * 2));
}
