#include "app.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { Width = 4096, Disabled = 0, Short = 3, Oversized = 4 };

static uint16_t meter(uint32_t camera) {
    assert(camera <= Oversized);
    if (camera == Disabled) return 0;
    return camera == 1 ? 32767 : UINT16_MAX;
}

static uint16_t sample(uint32_t camera, size_t column) {
    return (uint16_t)(camera * 17 + column * 109);
}

/* Imported by CInteropCapture.fetch. Only the supplied converter may call back into Blade. */
uint64_t sensor_row(uint32_t camera, uint8_t *pixels, size_t n, uint16_t gain,
                    uint8_t (*convert)(uint16_t, uint16_t)) {
    assert(camera != Disabled && n > 0 && n <= Width);
    size_t count = camera == Short ? n - 1 : n;
    for (size_t i = 0; i < count; ++i)
        pixels[i] = convert(sample(camera, i), gain);
    return camera == Oversized ? n + 1 : count;
}

int main(void) {
    uint16_t samples[Width];
    uint8_t expected[Width], pixels[Width + 1];
    memset(pixels, 0xa5, sizeof pixels);
    assert(capture_row(meter, UINT32_MAX, pixels, 0) == 0);
    assert(capture_row(meter, UINT32_MAX, pixels, Width + 1) == 0);
    assert(capture_row(meter, Disabled, pixels, Width) == 0);
    for (size_t i = 0; i <= Width; ++i) assert(pixels[i] == 0xa5);
    assert(capture_row(meter, Short, pixels, Width) == 0);
    assert(pixels[Width - 1] == 0xa5);
    assert(capture_row(meter, Oversized, pixels, Width) == 0);
    assert(pixels[Width] == 0xa5);

    for (size_t n = 1; n <= Width; ++n) {
        uint32_t camera = 1 + n % 2;
        for (size_t i = 0; i < n; ++i) samples[i] = sample(camera, i);
        assert(render_gray(samples, n, expected, n, meter(camera)) == n);
        pixels[n] = 0xa5;
        assert(capture_row(meter, camera, pixels, n) == n);
        assert(memcmp(pixels, expected, n) == 0);
        assert(pixels[n] == 0xa5);
    }
    puts("bridge: widths 1 through 4096 passed");
    return 0;
}
