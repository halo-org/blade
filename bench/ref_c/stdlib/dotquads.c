#include "dotquads.h"

/* All four generated octets have three columns. Accept only decimal
   triples whose first digit is nonzero and whose value fits in a byte. */
static uint64_t parse_quad(const char text[15]) {
    uint64_t address = 0;
    for (unsigned i = 0; i < 4; ++i) {
        const char *field = text + 4*i;
        if (field[0] == '0' || (i < 3 && field[3] != '.')) return 0;
        unsigned byte = 0;
        for (unsigned j = 0; j < 3; ++j) {
            if (field[j] < '0' || field[j] > '9') return 0;
            byte = 10*byte + (field[j]-'0');
        }
        if (byte > 255) return 0;
        address = 256*address + byte;
    }
    return address;
}

uint64_t dotquads_sample(uint64_t h, unsigned seed, unsigned slot, unsigned bits) {
    static const char *const bad[] = {"010", "256", "-01", " 88"};
    unsigned octets[4];
    for (unsigned i = 0; i < 4; ++i) octets[i] = 100 + (seed*17 + i*37)%156;
    char text[19];
    int n = snprintf(text, sizeof text, "%u.%u.%u.%u/%u",
                     octets[0], octets[1], octets[2], octets[3], bits);
    check(n == 17 || n == 18, "IPv4 network width");
    char damaged[15];
    memcpy(damaged, text, 15);
    memcpy(damaged + slot*4, bad[seed%4], 3);
    for (unsigned i = 0; i < 15; ++i) h = fold(h, damaged[i]);
    uint64_t broken = parse_quad(damaged);
    h = fold(fold(h, broken ? 4 : 0), broken);
    for (int i = 0; i < n; ++i) h = fold(h, text[i]);
    uint64_t host = parse_quad(text), size = UINT64_C(1) << (32-bits);
    uint64_t first = host / size * size, last = first + size - 1;
    uint64_t twin = host ^ (UINT64_C(1) << (seed%32));
    h = fold(fold(fold(h, host), bits), first);
    h = fold(h, host >= first && host <= last);
    return fold(h, twin >= first && twin <= last);
}
