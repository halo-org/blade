#include "snapshots.h"

uint64_t start_sum(enum sum_kind kind) {
    if (kind == sum_fnv) return UINT64_C(0xcbf29ce484222325);
    if (kind == sum_adler) return 1;
    return UINT32_MAX;
}

uint64_t extend_sum(enum sum_kind kind, uint64_t state, const uint8_t *s, size_t n) {
    if (kind == sum_fnv) {
        for (size_t i = 0; i < n; ++i) state = fold(state, s[i]);
        return state;
    }
    if (kind == sum_adler) {
        uint32_t a = state & 65535, b = state >> 16;
        for (size_t i = 0; i < n; ++i) {
            a = (a+s[i]) % 65521;
            b = (b+a) % 65521;
        }
        return (b << 16) | a;
    }
    uint32_t polynomial = kind == sum_ieee ? 0xedb88320 : 0x82f63b78;
    uint32_t crc = state;
    for (size_t i = 0; i < n; ++i) {
        crc ^= s[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1) ? polynomial : 0);
    }
    return crc;
}

uint64_t finish_sum(enum sum_kind kind, uint64_t state) {
    return kind == sum_ieee || kind == sum_castagnoli ? state ^ UINT32_MAX : state;
}
