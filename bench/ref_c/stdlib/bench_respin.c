#define _POSIX_C_SOURCE 200809L
#include "respin.h"
#include "../timer.h"

static uint64_t respin(const char *text) {
    uint64_t h = 1;
    size_t n = strlen(text);
    for (size_t i = 0; i < 1024; ++i) h = resp_prefix(h, text, i%(n+1));
    return h;
}

void bench_respin(void) {
    uint64_t start;
    start = now_ns();
    measure("resp-in-pipeline", 1024, start,
            respin("+OK\r\n-ERR retry\r\n:42\r\n"), 0xc2531cfbf56cb05d);
    start = now_ns();
    measure("resp-in-request", 1024, start,
            respin("*3\r\n$3\r\nSET\r\n$1\r\nk\r\n$4\r\na\r\nb\r\n"), 0xdfb7421ac7ad25e8);
    start = now_ns();
    measure("resp-in-null", 1024, start, respin("*3\r\n$-1\r\n*-1\r\n_\r\n"), 0xe5082602dac08cb4);
    start = now_ns();
    measure("resp-in-empty", 1024, start,
            respin("*4\r\n$0\r\n\r\n*0\r\n%0\r\n~0\r\n"), 0xd51883221df7bb3e);
    start = now_ns();
    measure("resp-in-mixed", 1024, start,
            respin("%2\r\n+a\r\n~2\r\n:1\r\n:2\r\n+b\r\n*2\r\n#t\r\n#f\r\n"), 0xd7ee26f8f0b80493);
    start = now_ns();
    measure("resp-in-signed", 1024, start,
            respin(":+9223372036854775807\r\n:-9223372036854775808\r\n"), 0x21d9ce3fa739d6bf);
    start = now_ns();
    measure("resp-in-overflow", 1024, start, respin(":9223372036854775808\r\n"), 0xa6abe65d16c5be1a);
    start = now_ns();
    measure("resp-in-underflow", 1024, start,
            respin("*1\r\n:-9223372036854775809\r\n"), 0xf2c88a96d2e2bada);
    start = now_ns();
    measure("resp-in-boolean", 1024, start, respin("~3\r\n#t\r\n#f\r\n#F\r\n"), 0x405d37096fd26b12);
    start = now_ns();
    measure("resp-in-bulk-limit", 1024, start, respin("$32768\r\nabc"), 0xed2bb0a7d3003b61);
    start = now_ns();
    measure("resp-in-bulk-over", 1024, start, respin("$32769\r\nabc"), 0x88e6e3865430160e);
    start = now_ns();
    measure("resp-in-arity", 1024, start, respin("%4097\r\n"), 0x4d060f2757141001);
    start = now_ns();
    measure("resp-in-depth", 1024, start,
            respin("*1\r\n*1\r\n*1\r\n*1\r\n*1\r\n*1\r\n*1\r\n*1\r\n"
                   "*1\r\n*1\r\n*1\r\n*1\r\n*1\r\n*1\r\n*1\r\n*1\r\n:1\r\n"), 0xb0aa2d73a9f63145);
    start = now_ns();
    measure("resp-in-nesting", 1024, start,
            respin("*1\r\n*1\r\n*1\r\n*1\r\n*1\r\n*1\r\n*1\r\n*1\r\n"
                   "*1\r\n*1\r\n*1\r\n*1\r\n*1\r\n*1\r\n*1\r\n*1\r\n*1\r\n:1\r\n"), 0x441c1ff2f6f8d685);
    start = now_ns();
    measure("resp-in-line-ending", 1024, start, respin("*2\r\n+ok\r\n-oops\n"), 0x2ec902afa0493781);
    start = now_ns();
    measure("resp-in-bulk-tail", 1024, start, respin("$4\r\nthree\r\n"), 0x73ecada105ad04a);
}
