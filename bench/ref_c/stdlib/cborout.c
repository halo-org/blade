#include "cborout.h"

size_t put_scalar(unsigned major, uint64_t arg, const uint8_t *data,
                  uint8_t *dst, size_t capacity) {
    size_t payload = major >= 2 ? (size_t)arg : 0;
    uint8_t header[9];
    unsigned n = 1;
    header[0] = major * 32;
    if (arg < 24) {
        header[0] += arg;
    } else {
        unsigned width = 1, code = 24;
        while (width < 8 && (arg >> (8*width))) {
            width *= 2;
            ++code;
        }
        header[0] += code;
        n += width;
        while (width) {
            header[width--] = arg;
            arg >>= 8;
        }
    }
    if (n > capacity || payload > capacity-n) return 0;
    memcpy(dst, header, n);
    if (payload) memcpy(dst+n, data, payload);
    return n+payload;
}
