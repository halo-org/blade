#include "kernel.h"
#include <stdio.h>

int main(void) {
    uint8_t data[MAX_PROOF + 1];
    size_t n = fread(data,1,sizeof data,stdin);
    if (ferror(stdin) || !verify(data,n)) return 1;
    printf("verified %zu theorems, %zu kernel steps\n",theorem_count,n);
    return 0;
}
