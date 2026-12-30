#define _POSIX_C_SOURCE 200809L
#include "majorities.h"
#include "../timer.h"

static uint64_t majorities(unsigned n, unsigned bias) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = majorities_sample(h, i, n, bias);
    return h;
}

void bench_majorities(void) {
    uint64_t start;
    start = now_ns();
    measure("majorities-7-bias-0", 64, start, majorities(7, 0), 0x83b2880f8b08d329);
    start = now_ns();
    measure("majorities-7-bias-4", 64, start, majorities(7, 4), 0xb56171d4a71d68c6);
    start = now_ns();
    measure("majorities-7-bias-6", 64, start, majorities(7, 6), 0x6e0ac9e87e5c07f1);
    start = now_ns();
    measure("majorities-7-bias-10", 64, start, majorities(7, 10), 0x83a13b52020be7b5);
    start = now_ns();
    measure("majorities-23-bias-0", 64, start, majorities(23, 0), 0xccdf4e9cf553f339);
    start = now_ns();
    measure("majorities-23-bias-4", 64, start, majorities(23, 4), 0xc60c1a9cb2da1055);
    start = now_ns();
    measure("majorities-23-bias-6", 64, start, majorities(23, 6), 0x3153279d8123b65a);
    start = now_ns();
    measure("majorities-23-bias-10", 64, start, majorities(23, 10), 0xa7dcb430df63cff2);
    start = now_ns();
    measure("majorities-49-bias-0", 64, start, majorities(49, 0), 0xb47618909a7a954c);
    start = now_ns();
    measure("majorities-49-bias-4", 64, start, majorities(49, 4), 0x6edd5a5f8006697e);
    start = now_ns();
    measure("majorities-49-bias-6", 64, start, majorities(49, 6), 0xd93ade0815ee4127);
    start = now_ns();
    measure("majorities-49-bias-10", 64, start, majorities(49, 10), 0xc60705b68857b0e2);
    start = now_ns();
    measure("majorities-96-bias-0", 64, start, majorities(96, 0), 0x6547bce917c93f68);
    start = now_ns();
    measure("majorities-96-bias-4", 64, start, majorities(96, 4), 0x713f24caa8185cd6);
    start = now_ns();
    measure("majorities-96-bias-6", 64, start, majorities(96, 6), 0x443e5d6a46d82485);
    start = now_ns();
    measure("majorities-96-bias-10", 64, start, majorities(96, 10), 0x4b4dc627eae4c0e2);
}
