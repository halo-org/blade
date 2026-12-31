#include "lib.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

enum { Width = 4096 };

static void *check_rows(void *arg) {
    const uint16_t gain = *(const uint16_t *)arg;
    uint16_t samples[Width + 1];
    uint8_t pixels[Width + 1];
    pixels[Width] = 0xa5;

    for (unsigned base = 0; base <= UINT16_MAX; base += Width) {
        for (size_t i = 0; i < Width; ++i) samples[i] = (uint16_t)(base + i);
        assert(render_gray(samples, Width, pixels, Width, gain) == Width);
        assert(pixels[Width] == 0xa5);
        for (size_t i = 0; i < Width; ++i) {
            assert(samples[i] == base + i);
            uint32_t scaled = samples[i] * (gain + 1u);
            assert(pixels[i] == scaled / 16777216u);
            assert(gray8(samples[i], gain) == pixels[i]);
        }
    }

    samples[Width] = UINT16_MAX;
    memset(pixels, 0xa5, sizeof pixels);
    assert(render_gray(samples, 0, pixels, Width, gain) == 0);
    assert(render_gray(samples, Width, pixels, Width - 1, gain) == 0);
    assert(render_gray(samples, Width + 1, pixels, Width + 1, gain) == 0);
    assert(render_gray(samples, Width, pixels, Width, 0) == 0);
    for (size_t i = 0; i <= Width; ++i) assert(pixels[i] == 0xa5);
    return NULL;
}

int main(void) {
    uint16_t gains[] = { 1, 32767, 49151, UINT16_MAX };
    enum { Workers = sizeof gains / sizeof gains[0] };
    pthread_t workers[Workers];
    for (size_t i = 0; i < Workers; ++i)
        assert(pthread_create(&workers[i], NULL, check_rows, &gains[i]) == 0);
    for (size_t i = 0; i < Workers; ++i)
        assert(pthread_join(workers[i], NULL) == 0);
    puts("host: 65536 samples at four gains passed");
    return 0;
}
