#include "../byte_scan.c"
#include <ctype.h>

int main(void) {
    for (int i = 0; i < 256; ++i) source[i] = i;
    run();
    for (int i = 0; i < 256; ++i) {
        int want = isspace(i) ? 1 : i && strchr("()[]{}", i) ? 2 :
                   i && strchr(",:;", i) ? 4 : i == '"' ? 8 : 0;
        check(flags[i] == want, "byte class");
    }
}
