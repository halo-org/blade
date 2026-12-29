#define _POSIX_C_SOURCE 200809L
#include "sharedruns.h"
#include "../timer.h"

static uint64_t sharedruns(unsigned n, unsigned kinds) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 64; ++i)
        h = sharedruns_sample(h, i, n, kinds);
    return h;
}

void bench_sharedruns(void) {
    uint64_t start;
    start = now_ns();
    measure("sharedruns-7-kinds-2", 64, start, sharedruns(7, 2), 0xf279ab03b464beba);
    start = now_ns();
    measure("sharedruns-7-kinds-5", 64, start, sharedruns(7, 5), 0x970df334b42e8063);
    start = now_ns();
    measure("sharedruns-7-kinds-17", 64, start, sharedruns(7, 17), 0x8494119ad9a9f38b);
    start = now_ns();
    measure("sharedruns-7-kinds-256", 64, start, sharedruns(7, 256), 0x1adbdca613d9baeb);
    start = now_ns();
    measure("sharedruns-15-kinds-2", 64, start, sharedruns(15, 2), 0x4bdb2aff21c31171);
    start = now_ns();
    measure("sharedruns-15-kinds-5", 64, start, sharedruns(15, 5), 0xeecf2d20f591012c);
    start = now_ns();
    measure("sharedruns-15-kinds-17", 64, start, sharedruns(15, 17), 0x66ca534602439301);
    start = now_ns();
    measure("sharedruns-15-kinds-256", 64, start, sharedruns(15, 256), 0x2e902d36298db2e1);
    start = now_ns();
    measure("sharedruns-24-kinds-2", 64, start, sharedruns(24, 2), 0xaaca07a1a87fe288);
    start = now_ns();
    measure("sharedruns-24-kinds-5", 64, start, sharedruns(24, 5), 0xcf83a11521507ad6);
    start = now_ns();
    measure("sharedruns-24-kinds-17", 64, start, sharedruns(24, 17), 0x790da641b3d52043);
    start = now_ns();
    measure("sharedruns-24-kinds-256", 64, start, sharedruns(24, 256), 0x20dc978224b7ff64);
    start = now_ns();
    measure("sharedruns-33-kinds-2", 64, start, sharedruns(33, 2), 0x1200096f9ea4c123);
    start = now_ns();
    measure("sharedruns-33-kinds-5", 64, start, sharedruns(33, 5), 0xa00d3669d7107052);
    start = now_ns();
    measure("sharedruns-33-kinds-17", 64, start, sharedruns(33, 17), 0x46bdc7812bd5ac24);
    start = now_ns();
    measure("sharedruns-33-kinds-256", 64, start, sharedruns(33, 256), 0x34ffe23b4ffe4276);
}
