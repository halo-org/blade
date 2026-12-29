#include "readings.h"
#include "numbers.h"

/* Locate a whole field first. Derive the stops a bounded reader would
   encounter independently of the numeric parser. */
uint64_t read_fields(uint64_t h, const uint8_t *data, size_t n, size_t width) {
    while (n) {
        const uint8_t *delimiter = memchr(data, ';', n);
        size_t digits = delimiter ? (size_t)(delimiter-data) : n;
        size_t consumed = digits + (delimiter != NULL);
        size_t tail = consumed;
        while (tail > width) {
            h = fold(fold(h, 1), width);
            tail -= width;
        }
        unsigned stop = delimiter ? 0 : tail == width ? 1 : 2;
        h = fold(fold(h, stop), tail);
        for (enum notation kind = decimal; kind <= hexadecimal; ++kind) {
            struct number parsed = read_number(data, digits, kind);
            h = fold(fold(h, parsed.ok), parsed.bits);
        }
        data += consumed;
        n -= consumed;
    }
    return h;
}
