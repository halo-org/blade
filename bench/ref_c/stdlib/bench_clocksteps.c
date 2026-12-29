#define _POSIX_C_SOURCE 200809L
#include "clocksteps.h"
#include "../timer.h"

static uint64_t clocksteps(unsigned gap, unsigned step) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 128; ++i)
        h = clocksteps_sample(h, i, gap, step);
    return h;
}

void bench_clocksteps(void) {
    uint64_t start;
    start = now_ns();
    measure("clock-3-step-0", 128, start, clocksteps(3, 0), 0x81354be979cf4c01);
    start = now_ns();
    measure("clock-3-step-1", 128, start, clocksteps(3, 1), 0x348170ca395e5848);
    start = now_ns();
    measure("clock-3-step-17", 128, start, clocksteps(3, 17), 0x2247ea35b537435d);
    start = now_ns();
    measure("clock-3-step-255", 128, start, clocksteps(3, 255), 0x8d1d2155b7f62401);
    start = now_ns();
    measure("clock-31-step-0", 128, start, clocksteps(31, 0), 0x2fa584281759bd01);
    start = now_ns();
    measure("clock-31-step-1", 128, start, clocksteps(31, 1), 0x47ad551a00b9cab8);
    start = now_ns();
    measure("clock-31-step-17", 128, start, clocksteps(31, 17), 0x56cc8e84b98ecde5);
    start = now_ns();
    measure("clock-31-step-255", 128, start, clocksteps(31, 255), 0x6e5603319502d301);
    start = now_ns();
    measure("clock-255-step-0", 128, start, clocksteps(255, 0), 0xc7ef9c93b11d5a01);
    start = now_ns();
    measure("clock-255-step-1", 128, start, clocksteps(255, 1), 0x2291cefb8723bf01);
    start = now_ns();
    measure("clock-255-step-17", 128, start, clocksteps(255, 17), 0x586b7111f418232d);
    start = now_ns();
    measure("clock-255-step-255", 128, start, clocksteps(255, 255), 0x3c534d8118bdd881);
    start = now_ns();
    measure("clock-4096-step-0", 128, start, clocksteps(4096, 0), 0xce3e774a380d6c01);
    start = now_ns();
    measure("clock-4096-step-1", 128, start, clocksteps(4096, 1), 0x76de5b117a8b6e01);
    start = now_ns();
    measure("clock-4096-step-17", 128, start, clocksteps(4096, 17), 0xdde2e683d98b3601);
    start = now_ns();
    measure("clock-4096-step-255", 128, start, clocksteps(4096, 255), 0x7e37c24c793ede81);
}
