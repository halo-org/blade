#define _POSIX_C_SOURCE 200809L
#include "scale.h"
#include <stdlib.h>
#include <sys/resource.h>
#include <time.h>

static char source[S1_MAX_BYTES+1];
static Tree tree={.core=true};
static Module program;

typedef struct { uint64_t time[5]; long rss[4]; } Profile;
static uint64_t now(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC,&ts)) exit(1);
    return (uint64_t)ts.tv_sec*1000000000u+(uint64_t)ts.tv_nsec;
}
static long rss(void) {
    struct rusage usage;
    if (getrusage(RUSAGE_SELF,&usage)) exit(1);
    return usage.ru_maxrss;
}

enum Mode { AUTO, SCALAR, SSE2, AVX2, BASELINE };
static const char *const names[]={"auto","scalar","sse2","avx2","baseline"};

static int parse_mode(Tree *t, size_t size, enum Mode mode) {
    if (mode==AVX2) return parse_avx2(t,source,size);
    if (mode==SSE2) return parse_sse2(t,source,size);
    if (mode==AUTO) {
        int ok=__builtin_cpu_supports("avx2") ? parse_avx2(t,source,size)
                                              : parse_sse2(t,source,size);
        if (ok) return 1;
    }
    return parse(t,source,size);
}

static int parity(size_t size, enum Mode mode) {
    Tree fast={.core=true};
    int ok=parse_mode(&fast,size,mode) && fast.count==tree.count &&
           fast.tokens==tree.tokens && fast.cursor==tree.cursor && fast.size==tree.size;
    for (unsigned i=0; ok && i<tree.count; ++i) {
        Node a=tree.nodes[i], b=fast.nodes[i];
        ok=a.pos==b.pos && a.len==b.len && a.rule==b.rule && a.end==b.end && a.flat==b.flat;
    }
    free(fast.nodes);
    if (!ok) fprintf(stderr,"%s tree mismatch or fallback required\n",names[mode]);
    return ok;
}

static int build(const char *path, const char *output, enum Mode mode, Profile *p) {
    uint64_t start=now();
    FILE *file=fopen(path,"rb");
    if (!file) return 1;
    size_t n=fread(source,1,sizeof source,file);
    int failed=ferror(file);
    if (fclose(file) || failed) return 1;
    if (!parse_mode(&tree,n,mode)) return 2;
    p->rss[0]=rss();
    uint64_t checked=now();
    if (!lower(&tree,&program)) return 3;
    p->rss[1]=rss();
    uint64_t proved=now();
    if (!prove(&program,mode==BASELINE)) return 4;
    p->rss[2]=rss();
    uint64_t emitted=now();
    if (!emit(&program,output)) return 5;
    p->rss[3]=rss();
    uint64_t end=now();
    p->time[0]=checked-start;
    p->time[1]=proved-checked;
    p->time[2]=emitted-proved;
    p->time[3]=end-emitted;
    p->time[4]=end-start;
    return 0;
}

static void profile(const Profile *data, unsigned n) {
    const char *const phase[]={"lex_parse", "check_mir", "vcgen_prove", "dev_emit_elf", "total_dev"};
    unsigned lines=0;
    for (unsigned i=0; i<tree.size; ++i) lines+=source[i]=='\n';
    printf("loc_compiled=%u source_bytes=%u functions=%u mir_nodes=%u vcs=%u elf_bytes=%u\n",
           lines,tree.size,program.count,program.mir,program.vcs,program.bytes);
    for (unsigned k=0; k<5; ++k) {
        uint64_t samples[11];
        for (unsigned i=0; i<n; ++i) {
            unsigned j=i;
            while (j && samples[j-1]>data[i].time[k]) { samples[j]=samples[j-1]; --j; }
            samples[j]=data[i].time[k];
        }
        printf("%s_ms=%.6f first_%s_ms=%.6f",phase[k],samples[n/2]/1e6,
               phase[k],data[0].time[k]/1e6);
        if (k<4) printf(" %s_rss_mb=%.6f",phase[k],data[0].rss[k]*0.001024);
        putchar('\n');
    }
    printf("peak_rss_mb=%.6f\n",data[n-1].rss[3]*0.001024);
}

int main(int argc, char **argv) {
    if (argc==5 && !strcmp(argv[1],"generate")) {
        char *end;
        unsigned long count=strtoul(argv[2],&end,10);
        return *end || count>FUNCTIONS || !generate((unsigned)count,argv[3],argv[4]);
    }
    int compare=argc==3 && !strcmp(argv[1],"parity");
    enum Mode mode=AUTO;
    if (argc==5) {
        while (mode<=BASELINE && strcmp(argv[4],names[mode])) ++mode;
        if (mode>BASELINE) return 1;
    }
    if ((compare || mode==AVX2) && !__builtin_cpu_supports("avx2")) {
        fputs("AVX2 required for the full parity benchmark\n",stderr);
        return 1;
    }
    if (compare || (argc==3 && !strcmp(argv[1],"format"))) {
        FILE *f=fopen(argv[2],"rb");
        if (!f) return 1;
        size_t size=fread(source,1,sizeof source,f);
        int valid=!ferror(f) && parse(&tree,source,size);
        if (fclose(f)) valid=0;
        if (valid && compare) valid=parity(size,SSE2) && parity(size,AVX2);
        else if (valid) format(&tree,stdout,false);
        free(tree.nodes);
        return !valid || fflush(stdout) || ferror(stdout);
    }
    if (argc<4 || argc>5 || (strcmp(argv[1],"build") && strcmp(argv[1],"bench"))) {
        fputs("scale build|bench SRC ELF [scalar|sse2|avx2|baseline|auto]\n"
              "scale generate N SRC ORACLE | format SRC | parity SRC\n",stderr);
        return 1;
    }
    unsigned n=!strcmp(argv[1],"bench") ? 11 : 1;
    Profile results[11];
    for (unsigned i=0; i<n; ++i) {
        int error=build(argv[2],argv[3],mode,&results[i]);
        if (error) {
            fprintf(stderr,"rejected at phase %d\n",error);
            free(tree.nodes);
            return error;
        }
    }
    printf("parser=%s\n",names[mode]);
    profile(results,n);
    free(tree.nodes);
    return 0;
}
