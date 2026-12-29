#include "buffers.h"
#include "numbers.h"

int refill(struct input *in, const uint8_t *data, size_t cap, size_t n) {
    if (in->remaining || n > cap) return 0;
    *in = (struct input){data, n};
    return 1;
}

unsigned peek_input(const struct input *in, size_t at) {
    return at < in->remaining ? in->data[at] : 256;
}

unsigned take_byte(struct input *in) {
    if (!in->remaining) return 256;
    --in->remaining;
    return *in->data++;
}

struct chunk take_until(struct input *in, uint8_t *out, size_t cap, uint8_t end) {
    size_t n = in->remaining < cap ? in->remaining : cap;
    const uint8_t *p = memchr(in->data, end, n);
    if (p) n = (size_t)(p - in->data) + 1;
    memcpy(out, in->data, n);
    in->data += n;
    in->remaining -= n;
    return (struct chunk){n, p ? 0 : n == cap ? 1 : 2};
}

size_t append_bytes(uint8_t *buf, size_t cap, size_t *used, const uint8_t *src, size_t n) {
    if (n > cap - *used) n = cap - *used;
    memcpy(buf + *used, src, n);
    *used += n;
    return n;
}

int drain(uint8_t *buf, size_t *used, size_t n) {
    if (n > *used) return 0;
    *used -= n;
    memmove(buf, buf + n, *used);
    return 1;
}

struct progress append_digits(uint8_t *buf, size_t cap, size_t *used, uint64_t x, size_t off) {
    uint8_t digits[20];
    size_t width = write_number(digits, sizeof digits, x, decimal);
    size_t next = off < width ? off + append_bytes(buf, cap, used, digits + off, width-off) : width;
    return (struct progress){next, next == width};
}
