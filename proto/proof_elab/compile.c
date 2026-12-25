#include "elab.h"
#include <stdio.h>
#include <string.h>

int main(void) {
    char script[8192];
    Proof proof;
    size_t n = fread(script,1,sizeof script,stdin);
    if (n == sizeof script || ferror(stdin) || memchr(script,0,n)) return 1;
    script[n] = 0;
    if (!elaborate(script,&proof,NULL)) {
        fprintf(stderr,"proof failed after %zu steps\n",proof.n);
        return 1;
    }
    return fwrite(proof.data,1,proof.n,stdout) != proof.n || fflush(stdout) != 0;
}
