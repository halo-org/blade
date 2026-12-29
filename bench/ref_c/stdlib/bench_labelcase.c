#define _POSIX_C_SOURCE 200809L
#include "labelcase.h"
#include "../timer.h"

static uint64_t labelcase(uint64_t x, uint64_t y) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i) h = labelcase_sample(h, i, x, y);
    return h;
}

void bench_labelcase(void) {
    uint64_t start;
    start = now_ns();
    measure("dns-1-base-48", 128, start, labelcase(1, 48), 0x18c1442aed174f81);
    start = now_ns();
    measure("dns-1-base-64", 128, start, labelcase(1, 64), 0x0d9cf627ecafbf61);
    start = now_ns();
    measure("dns-1-base-80", 128, start, labelcase(1, 80), 0xbef524c64e251a61);
    start = now_ns();
    measure("dns-1-base-224", 128, start, labelcase(1, 224), 0xded569252cc94601);
    start = now_ns();
    measure("dns-15-base-48", 128, start, labelcase(15, 48), 0x483dc38675477b71);
    start = now_ns();
    measure("dns-15-base-64", 128, start, labelcase(15, 64), 0xf3940868346ffd09);
    start = now_ns();
    measure("dns-15-base-80", 128, start, labelcase(15, 80), 0x7256650cd2c78119);
    start = now_ns();
    measure("dns-15-base-224", 128, start, labelcase(15, 224), 0x06f00563eadc5339);
    start = now_ns();
    measure("dns-62-base-48", 128, start, labelcase(62, 48), 0x5821ca2c78398631);
    start = now_ns();
    measure("dns-62-base-64", 128, start, labelcase(62, 64), 0x8ca1170bd17cde91);
    start = now_ns();
    measure("dns-62-base-80", 128, start, labelcase(62, 80), 0x3004e351b84df931);
    start = now_ns();
    measure("dns-62-base-224", 128, start, labelcase(62, 224), 0x3086457a9eb1d011);
    start = now_ns();
    measure("dns-63-base-48", 128, start, labelcase(63, 48), 0x398975c8d0022f96);
    start = now_ns();
    measure("dns-63-base-64", 128, start, labelcase(63, 64), 0x37158f8d7ea7bc56);
    start = now_ns();
    measure("dns-63-base-80", 128, start, labelcase(63, 80), 0x1a1e035ffec78076);
    start = now_ns();
    measure("dns-63-base-224", 128, start, labelcase(63, 224), 0xf656aed876240786);
}
