#include "canon.h"
#include <stdlib.h>

static int run(Tree *t, Output *out, const char *mode, const char *src, size_t size) {
    if (!parse(t,src,size)) {
        fprintf(stderr,"S1 syntax error at byte %u\n",t->cursor);
        return 1;
    }
    if (!canonical(t,out)) {
        fprintf(stderr,"duplicate import/export or document exceeds capacity\n");
        return 1;
    }
    if (!strcmp(mode,"--fmt")) return fwrite(out->text,1,out->size,stdout)==out->size ? 0 : 2;
    enum Issue issue=verify(t);
    if (issue==OK && !strcmp(mode,"--check") &&
        (size!=out->size || memcmp(src,out->text,size))) issue=STYLE;
    if (issue!=OK) fprintf(stderr,"%s\n",rules[issue]);
    return issue!=OK;
}

int main(int argc, char **argv) {
    const char *mode=argc==2 ? argv[1] : "--fmt";
    if (argc==2 && !strcmp(mode,"--rules")) {
        for (unsigned j=1; j<CLASS_COUNT; ++j) puts(rules[j]);
        return 0;
    }
    if (argc>2 || (strcmp(mode,"--check") && strcmp(mode,"--verify") && strcmp(mode,"--fmt"))) {
        fprintf(stderr,"usage: canon [--fmt|--verify|--check|--rules] < module.blade\n");
        return 2;
    }
    Tree t={0};
    Output out={0};
    char *src=malloc(S1_MAX_BYTES+1);
    if (!src) return 2;
    size_t n=fread(src,1,S1_MAX_BYTES+1,stdin);
    int rc=ferror(stdin) || n>S1_MAX_BYTES ? 2 : run(&t,&out,mode,src,n);
    free(src); free(t.nodes); free(out.text);
    return rc;
}
