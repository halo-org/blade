#define _POSIX_C_SOURCE 200809L
#include "resends.h"
#include "../timer.h"

static uint64_t resends(unsigned x, unsigned y) {
    uint64_t h = 1;
    for (unsigned i = 0; i < 256; ++i) h = resend_frame(h, i, x, y);
    return h;
}

void bench_resends(void) {
    uint64_t start;
    start = now_ns();
    measure("echo-1-repeat", 256, start, resends(1, 0), 0xd36e0a734654d601);
    start = now_ns();
    measure("echo-1-extra", 256, start, resends(1, 1), 0xc9de58cac097e201);
    start = now_ns();
    measure("echo-1-eof", 256, start, resends(1, 2), 0x1db4f47e3b22c801);
    start = now_ns();
    measure("echo-1-reset", 256, start, resends(1, 3), 0xe875ac82b76abe01);
    start = now_ns();
    measure("echo-15-repeat", 256, start, resends(15, 0), 0x2f090f2f8a0b5d81);
    start = now_ns();
    measure("echo-15-extra", 256, start, resends(15, 1), 0xd31d4206d89d3581);
    start = now_ns();
    measure("echo-15-eof", 256, start, resends(15, 2), 0x99b36f2c5ea39381);
    start = now_ns();
    measure("echo-15-reset", 256, start, resends(15, 3), 0xd746f52a655f7f41);
    start = now_ns();
    measure("echo-32-repeat", 256, start, resends(32, 0), 0xa3897a24a3944be1);
    start = now_ns();
    measure("echo-32-extra", 256, start, resends(32, 1), 0xe543bee03fd64b61);
    start = now_ns();
    measure("echo-32-eof", 256, start, resends(32, 2), 0xa33aeadf1353e161);
    start = now_ns();
    measure("echo-32-reset", 256, start, resends(32, 3), 0x63dbd8aaaf1794af);
    start = now_ns();
    measure("echo-63-repeat", 256, start, resends(63, 0), 0x3acc07798ec6601);
    start = now_ns();
    measure("echo-63-extra", 256, start, resends(63, 1), 0xc706bf8ea6031d81);
    start = now_ns();
    measure("echo-63-eof", 256, start, resends(63, 2), 0x828c76b091670a01);
    start = now_ns();
    measure("echo-63-reset", 256, start, resends(63, 3), 0xdf33e833a67a7791);
}
