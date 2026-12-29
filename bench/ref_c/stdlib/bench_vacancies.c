#define _POSIX_C_SOURCE 200809L
#include "vacancies.h"
#include "../timer.h"

static uint64_t vacancies(unsigned attempts, unsigned stride) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i) h = vacancies_sample(h, i, attempts, stride);
    return h;
}

void bench_vacancies(void) {
    uint64_t start;
    start = now_ns();
    measure("vacancy-7-step-1", 128, start, vacancies(7, 1), 0xf9c582b6b74a66b9);
    start = now_ns();
    measure("vacancy-7-step-6", 128, start, vacancies(7, 6), 0x1bf923d2a607a019);
    start = now_ns();
    measure("vacancy-7-step-13", 128, start, vacancies(7, 13), 0xbbef3c37003dd891);
    start = now_ns();
    measure("vacancy-7-step-32", 128, start, vacancies(7, 32), 0xf341dc3cdafb719);
    start = now_ns();
    measure("vacancy-16-step-1", 128, start, vacancies(16, 1), 0x468ea21d5db84711);
    start = now_ns();
    measure("vacancy-16-step-6", 128, start, vacancies(16, 6), 0xe05269db8c4e31f1);
    start = now_ns();
    measure("vacancy-16-step-13", 128, start, vacancies(16, 13), 0x4dfc6b954524e471);
    start = now_ns();
    measure("vacancy-16-step-32", 128, start, vacancies(16, 32), 0xcbdb9a7d95a90109);
    start = now_ns();
    measure("vacancy-33-step-1", 128, start, vacancies(33, 1), 0x645f00754ac5f9e9);
    start = now_ns();
    measure("vacancy-33-step-6", 128, start, vacancies(33, 6), 0xbadcb899348b1701);
    start = now_ns();
    measure("vacancy-33-step-13", 128, start, vacancies(33, 13), 0x2d3b023ee40699f1);
    start = now_ns();
    measure("vacancy-33-step-32", 128, start, vacancies(33, 32), 0x165e2e3d8a319799);
    start = now_ns();
    measure("vacancy-64-step-1", 128, start, vacancies(64, 1), 0x4a8d53823ea28e01);
    start = now_ns();
    measure("vacancy-64-step-6", 128, start, vacancies(64, 6), 0x146b7a4cdf51781);
    start = now_ns();
    measure("vacancy-64-step-13", 128, start, vacancies(64, 13), 0x5bf789d1648f5601);
    start = now_ns();
    measure("vacancy-64-step-32", 128, start, vacancies(64, 32), 0x93b07daf3310ab09);
}
