#include "../byte_scan.c"
#include "cases.h"
#include <ctype.h>

enum { block = 2 * 256 * 256 };

static void verify(size_t start) {
    for (size_t pos = start; pos < start + block; ++pos) {
        int i = source[pos];
        int want = isspace(i) ? 1 : i && strchr("()[]{}", i) ? 2 :
                   i && strchr(",:;", i) ? 4 : i == '"' ? 8 : 0;
        check(flags[pos] == want, "byte class");
    }
    feed(source + start, block);
    observe(flags + start, block);
}

int main(int argc, char **argv) {
    begin_cases(argc, argv);
    uint64_t seed = 11;
    for (int i = 0; i < 256; ++i) source[i] = i;
    for (int i = 256; i < block; ++i) source[i] = (unsigned char)random64(&seed);
    /* Every adjacent byte pair, with the last pair flush against the end. */
    for (int i = 0; i < 65536; ++i) {
        source[size - block + 2 * i] = i >> 8;
        source[size - block + 2 * i + 1] = i & 255;
    }
    memset(flags, 0xff, sizeof flags);
    run();
    verify(0);
    verify(size - block);
    for (size_t i = block; i < size - block; ++i) check(!flags[i], "NUL class");
    finish_cases();
}
