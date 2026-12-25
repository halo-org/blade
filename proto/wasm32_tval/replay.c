/* No producer or emitter linked. Inputs: trusted example MIR and two
   untrusted files per module (raw wasm and little-endian u16 PC vector). */
#include "examples.h"
#include <stdio.h>
#include <stdlib.h>
static size_t read_file(const char *name, const char *ext, void *p, size_t cap) {
    char path[128];
    snprintf(path,sizeof(path),"build/%s.%s",name,ext);
    FILE *in=fopen(path,"rb");
    if (!in) exit(1);
    size_t n=fread(p,1,cap,in);
    if (getc(in)!=EOF || ferror(in) || fclose(in)) exit(1);
    return n;
}
int main(void) {
    for (unsigned id=0; id<EXAMPLES; ++id) {
        Mir mir; Layout layout; Proof proof; uint8_t wasm[BINARY];
        const char *name=example(id,&mir,&layout);
        size_t n=read_file(name,"wasm",wasm,sizeof(wasm));
        size_t size=read_file(name,"proof",&proof,sizeof(proof));
        if (!check(&mir,wasm,n,&proof,size)) return 1;
    }
    printf("independent certificates replayed=%d\n",EXAMPLES);
    return 0;
}
