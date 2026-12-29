#include "records.h"

/* For the record fixtures, normalize wire data directly. Expand just the
   names and copy fixed-width network-order fields without decoding them. */
static int text_data(const uint8_t *p, size_t n) {
    if (!n) return 0;
    while (n) {
        size_t span = 1u + *p;
        if (span > n) return 0;
        n -= span;
        p += span;
    }
    return 1;
}

static int service_target(const uint8_t *p, size_t n) {
    if (n < 7 || n > 261) return 0;
    size_t pos = 6;
    while (pos < n && p[pos] && p[pos] <= 63) pos += 1u + p[pos];
    return pos == n-1 && !p[pos];
}

size_t expand_record(const uint8_t *wire, size_t n, size_t offset, uint8_t *out,
                     size_t capacity, size_t *written) {
    uint8_t owner[255], name[255];
    size_t owner_size, length;
    *written = 0;
    if (n > UINT16_MAX || offset >= n) return 0;
    size_t skip = dns_expand(wire, n, offset, owner, &owner_size);
    if (!skip || skip > n-offset || n-offset-skip < 10) return 0;
    const uint8_t *fixed = wire+offset+skip;
    size_t size = fixed[8]*256u + fixed[9];
    if (size > n-offset-skip-10 || fixed[0] || fixed[2] || fixed[3] != 1) return 0;
    const uint8_t *payload = fixed+10;
    length = size;
    switch (fixed[1]) {
    case 1: if (size != 4) return 0; break;
    case 28: if (size != 16) return 0; break;
    case 16: if (!text_data(payload, size)) return 0; break;
    case 33: if (!service_target(payload, size)) return 0; break;
    case 5: {
        size_t start = offset+skip+10;
        if (!size || dns_expand(wire, start+size, start, name, &length) != size) return 0;
        payload = name;
        break;
    }
    default: return 0;
    }
    size_t total = owner_size+10+length;
    if (total <= capacity && capacity <= UINT16_MAX) {
        memcpy(out, owner, owner_size);
        memcpy(out+owner_size, fixed, 8);
        out[owner_size+8] = (uint8_t)(length / 256);
        out[owner_size+9] = (uint8_t)length;
        memcpy(out+owner_size+10, payload, length);
        *written = total;
    }
    return skip+10+size;
}
