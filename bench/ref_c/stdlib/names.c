#include "names.h"

size_t name_write(const uint8_t *labels, size_t size, uint8_t *out, size_t capacity) {
    if (!size || size > 255 || size > capacity || capacity > 65535) return 0;
    size_t i = 0;
    while (i < size && labels[i]) {
        if (labels[i] > 63) return 0;
        i += 1 + labels[i];
    }
    if (i != size-1) return 0;
    memcpy(out, labels, size);
    return size;
}

struct question_view {
    uint8_t labels[255];
    size_t size;
    const uint8_t *fields;
};

static int one_question(const uint8_t *msg, size_t n, unsigned flags, struct question_view *v) {
    if (n < 17 || n > 65535 || (msg[2] & 0xf8) != flags || msg[4] || msg[5] != 1) return 0;
    size_t used = dns_expand(msg, n, 12, v->labels, &v->size);
    if (!used || used > n-16) return 0;
    v->fields = msg+12+used;
    return 1;
}

static unsigned lower_ascii(unsigned c) {
    return c >= 'A' && c <= 'Z' ? c + ('a'-'A') : c;
}

size_t response_match(const uint8_t *query, size_t n, const uint8_t *response, size_t m) {
    struct question_view a, b;
    if (!one_question(query, n, 0, &a) || !one_question(response, m, 0x80, &b)) return 0;
    if (memcmp(query, response, 2) || memcmp(a.fields, b.fields, 4) || a.size != b.size) return 0;
    for (size_t i = 0; i < a.size; ++i)
        if (lower_ascii(a.labels[i]) != lower_ascii(b.labels[i])) return 0;
    return 16 + a.size;
}
