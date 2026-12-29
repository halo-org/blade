#define _POSIX_C_SOURCE 200809L
#include "islands.h"
#include "../timer.h"

static uint64_t islands(unsigned n, unsigned density) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = islands_sample(h, i, n, density);
    return h;
}

void bench_islands(void) {
    uint64_t start;
    start = now_ns();
    measure("islands-3-density-1", 64, start, islands(3, 1), 0xe17e7e3728ae272a);
    start = now_ns();
    measure("islands-3-density-5", 64, start, islands(3, 5), 0x06609b1a0886cdd5);
    start = now_ns();
    measure("islands-3-density-9", 64, start, islands(3, 9), 0x12cd00a0d30d00bd);
    start = now_ns();
    measure("islands-3-density-14", 64, start, islands(3, 14), 0x088543950586eded);
    start = now_ns();
    measure("islands-5-density-1", 64, start, islands(5, 1), 0xe249ed30a8d8904a);
    start = now_ns();
    measure("islands-5-density-5", 64, start, islands(5, 5), 0x1912895fa4030704);
    start = now_ns();
    measure("islands-5-density-9", 64, start, islands(5, 9), 0x5ac392ea61303b08);
    start = now_ns();
    measure("islands-5-density-14", 64, start, islands(5, 14), 0x3b8eafdb844bc4ac);
    start = now_ns();
    measure("islands-7-density-1", 64, start, islands(7, 1), 0x7fbad5b8cf8b36b6);
    start = now_ns();
    measure("islands-7-density-5", 64, start, islands(7, 5), 0x546bd62c0f89ebae);
    start = now_ns();
    measure("islands-7-density-9", 64, start, islands(7, 9), 0x60e9b891f6a7beeb);
    start = now_ns();
    measure("islands-7-density-14", 64, start, islands(7, 14), 0xebfeba7ab0326631);
    start = now_ns();
    measure("islands-8-density-1", 64, start, islands(8, 1), 0xf8c3c132328adcf1);
    start = now_ns();
    measure("islands-8-density-5", 64, start, islands(8, 5), 0x08cc58442977b30a);
    start = now_ns();
    measure("islands-8-density-9", 64, start, islands(8, 9), 0xe5f5ccf87a337f79);
    start = now_ns();
    measure("islands-8-density-14", 64, start, islands(8, 14), 0x7384037e57e31f46);
}
