#include "agent.h"
#include <stdio.h>

static Unit modules[MODULES];
static Artifact objects[MODULES];
static uint8_t bytes[65536];

static bool read_file(const char *path, uint8_t *data, size_t cap, size_t *out) {
    FILE *fp=fopen(path,"rb");
    if (!fp) return false;
    *out=fread(data,1,cap,fp);
    bool ok=fgetc(fp)==EOF && !ferror(fp);
    return !fclose(fp) && ok;
}
static int error(const char *code) {
    fprintf(stderr,"{\"code\":\"%s\",\"v\":1}\n",code);
    return 2;
}

int main(int argc, char **argv) {
    enum { BIF=CACHE+1, BPF };
    static const char *const actions[]={"--emit=diagnostic","--query=goal","--query=type",
        "--query=effects","--query=bounds","--emit=trust-manifest","--emit=cache",
        "--emit=biface","--emit=bproof"};
    unsigned n=0, action=BPF+1;
    bool sexpr=false, warm=false;
    const char *target="x86_64-linux", *iface=NULL, *proof=NULL;
    for (int i=1; i<argc; ++i) {
        const char *s=argv[i];
        if (!strcmp(s,"--sexpr")) sexpr=true;
        else if (!strcmp(s,"--warm")) warm=true;
        else if (!strncmp(s,"--target=",9)) target=s+9;
        else if (!strncmp(s,"--biface=",9)) iface=s+9;
        else if (!strncmp(s,"--bproof=",9)) proof=s+9;
        else if (*s=='-') {
            if (action<=BPF) return error("usage");
            for (action=0; action<=BPF; ++action) if (!strcmp(s,actions[action])) break;
            if (action>BPF) return error("usage");
        } else {
            size_t size;
            if (n>=MODULES || !read_file(s,bytes,sizeof bytes,&size)) return error("io");
            if (!parse(&modules[n++],bytes,size)) return error("syntax");
        }
    }
    if (!n || action>BPF || (action!=CACHE && (iface || proof || warm)) ||
        (sexpr && action>CACHE)) return error("usage");
    Plan p;
    Failure failure={0};
    Report report;
    Cache cache={0};
    if (!plan(&p,modules,n,target)) return error("closure");
    if (action==DIAG || action==GOAL || action>=MANIFEST) {
        if (!solve(modules,&failure)) return error("empty-domain");
        if (failure.code && action!=GOAL) action=DIAG;
    }
    Buffer out={bytes,0,sizeof bytes};
    if (action>=MANIFEST) {
        if (!lower(&p,objects)) return error("wire-fragment");
        if (warm && !verify(&p,objects,&cache,&report)) return error("proof");
        if ((iface && !read_file(iface,objects->iface,WIRE,&objects->ni)) ||
            (proof && !read_file(proof,objects->proof,WIRE,&objects->np))) return error("io");
        if (!verify(&p,objects,&cache,&report)) return error("proof");
    }
    if (action==BIF) out=(Buffer){objects->iface,objects->ni,WIRE};
    else if (action==BPF) out=(Buffer){objects->proof,objects->np,WIRE};
    else if (!emit(&out,sexpr,(Query)action,&p,&failure,&report)) return error("output");
    bool failed=action==DIAG && failure.code;
    FILE *dest=failed ? stderr : stdout;
    if (fwrite(out.data,1,out.size,dest)!=out.size || fflush(dest)) return 2;
    return failed ? 1 : 0;
}
