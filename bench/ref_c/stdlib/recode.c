#include "recode.h"

/* Read the input as a bit stream. A length mismatch leaves output intact.
   Malformed digits and nonzero trailing bits clear the requested region. */
static int unpack_digits(const char *text, size_t n, unsigned bits, const char *alphabet,
                         uint8_t *out, size_t size) {
    const size_t digits = (8*size + bits - 1) / bits;
    if (n != (bits == 4 ? digits : (digits+3)/4*4)) return 0;
    unsigned word = 0, held = 0;
    size_t used = 0;
    for (size_t i = 0; i < digits; ++i) {
        const char *entry = strchr(alphabet, text[i]);
        if (!entry || !text[i]) goto invalid;
        word = (word << bits) + (unsigned)(entry-alphabet);
        held += bits;
        if (held >= 8) {
            held -= 8;
            out[used++] = (uint8_t)(word >> held);
        }
    }
    if ((word & ((1u << held)-1)) != 0) goto invalid;
    for (size_t i = digits; i < n; ++i)
        if (text[i] != '=') goto invalid;
    return 1;
invalid:
    memset(out, 0, size);
    return 0;
}

uint64_t recode_block(uint64_t h, size_t len, unsigned bits, unsigned serial) {
    const char *alphabet = bits == 4 ? "0123456789abcdef" :
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char text[128];
    uint8_t out[64];
    memset(out, 0xa5, sizeof out);
    unsigned word = 0, held = 0, mask = (1u << bits)-1;
    size_t written = 0;
    for (size_t j = 0; j < len; ++j) {
        word = (word << 8) + (uint8_t)(serial + j*73);
        held += 8;
        while (held >= bits) {
            held -= bits;
            text[written++] = alphabet[(word >> held) & mask];
        }
    }
    if (held) text[written++] = alphabet[(word << (bits-held)) & mask];
    size_t last = written-1;
    if (bits == 6)
        while (written % 4) text[written++] = '=';
    switch (serial % 4) {
        case 1: text[(serial/4) % written] = '?'; break;
        case 2: text[last] = bits == 4 ? 'A' : '/'; break;
        case 3: --written; break;
    }
    int ok = unpack_digits(text, written, bits, alphabet, out, len);
    h = fold(h, ok);
    for (size_t j = 0; j < written; ++j) h = fold(h, (unsigned char)text[j]);
    for (size_t j = 0; j < sizeof out; ++j) h = fold(h, out[j]);
    return h;
}
