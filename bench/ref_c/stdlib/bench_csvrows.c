#define _POSIX_C_SOURCE 200809L
#include "csvrows.h"
#include "../timer.h"

static uint64_t csvrows(const char *text) {
    size_t n = strlen(text);
    uint64_t h = 1;
    for (unsigned i = 0; i < 1024; ++i)
        h = csv_prefix(h, text, i%(n+1), i/(n+1)%9);
    return h;
}

void bench_csvrows(void) {
    uint64_t start;
    start = now_ns();
    measure("csv-in-table", 1024, start, csvrows("a,b,c\r\n1,2,3\r\n"), 0x5080fab1d93a75c5);
    start = now_ns();
    measure("csv-in-blank", 1024, start, csvrows("\r\n\n\r\n"), 0xe4ec3e8a3dbd3469);
    start = now_ns();
    measure("csv-in-holes", 1024, start, csvrows(",,,\r\n,,last,"), 0x2afe6a54c8272286);
    start = now_ns();
    measure("csv-in-quoted", 1024, start, csvrows("\"\",\",\",\" \"\r\n"), 0xa2ef2fe09c35d4d7);
    start = now_ns();
    measure("csv-in-multiline", 1024, start,
            csvrows("head,\"one\r\ntwo\nthree\",end\n"), 0xe7956510e4fdc215);
    start = now_ns();
    measure("csv-in-escape", 1024, start, csvrows("\"a\"\"b\"\"c\",\"\"\"\""), 0xbcca508a577d9a90);
    start = now_ns();
    measure("csv-in-width", 1024, start,
            csvrows("0123456789,\"0123456789\"\r\n"), 0x3eec39d9dbe1ed21);
    start = now_ns();
    measure("csv-in-spaces", 1024, start, csvrows("  ,a b,  xyz  \n\" \""), 0xb6c65274f423ef04);
    start = now_ns();
    measure("csv-in-mixed", 1024, start, csvrows("x,y\nz,\"a,b\"\r\nlast"), 0x7d2d78dd4139f230);
    start = now_ns();
    measure("csv-in-after-quote", 1024, start, csvrows("\"text\" ,x\r\n"), 0x2ac66c332ea24880);
    start = now_ns();
    measure("csv-in-bare-quote", 1024, start, csvrows("x,y\"z,\r\n"), 0xda67ac2eee178b1d);
    start = now_ns();
    measure("csv-in-open", 1024, start, csvrows("start,\"not closed\n"), 0xa101aeb9f1c23036);
    start = now_ns();
    measure("csv-in-cr", 1024, start, csvrows("abc\rxyz\r\n"), 0xbd9cc1e3b731edb4);
    start = now_ns();
    measure("csv-in-final-cr", 1024, start, csvrows("x,\"y\"\r"), 0x50ba3eca9c50d58);
    start = now_ns();
    measure("csv-in-odd-quotes", 1024, start, csvrows("\"\"\"\"\"\"\"\n"), 0x2403815596ef2689);
    start = now_ns();
    measure("csv-in-lines", 1024, start, csvrows("\"\r\",\"\n\",\"\r\n\"\r\n"), 0x46ed698e2485cb3c);
}
