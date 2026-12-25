#include "s1.h"
#include "scan.h"
#include <stdlib.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr,"%d: %s\n",__LINE__,#c); exit(1); } } while (0)
bool parse_scalar(Tree *, const char *, size_t);
bool parse_sse2(Tree *, const char *, size_t);
static Tree ref, alt, best;
static unsigned cases;

#ifdef S1_X86
static void masks(Scanner scan) {
    char buf[64];
    for (unsigned phase = 0; phase < 256; ++phase) {
        for (unsigned i = 0; i < 64; ++i) buf[i] = (char)(phase+i);
        Masks m = scan(buf);
        for (unsigned i = 0; i < 64; ++i) {
            unsigned c = (unsigned char)buf[i];
            bool delim = c==' ' || c==9 || c==10 || c==13 || c=='(' || c==')';
            bool plain = (c|32u)-'a' < 26 || c-'0' < 10 || c=='_';
            CHECK((m.open>>i & 1) == (c=='('));
            CHECK((m.close>>i & 1) == (c==')'));
            CHECK((m.delim>>i & 1) == delim);
            CHECK((m.unusual>>i & 1) == (!delim && !plain));
        }
    }
}
#endif

static void compare(const char *src, size_t size, bool core) {
    ref.core = alt.core = best.core = core;
    bool ok = parse_scalar(&ref,src,size);
    CHECK(parse_sse2(&alt,src,size) == ok);
    CHECK(parse(&best,src,size) == ok);
    CHECK(alt.cursor == ref.cursor && best.cursor == ref.cursor);
    if (ok) {
        CHECK(alt.tokens == ref.tokens && best.tokens == ref.tokens);
        CHECK(alt.count == ref.count && best.count == ref.count);
        CHECK(!memcmp(alt.nodes,ref.nodes,ref.count*sizeof(Node)));
        CHECK(!memcmp(best.nodes,ref.nodes,ref.count*sizeof(Node)));
    }
    ++cases;
}

static void exercise(const char *path) {
    FILE *f = fopen(path,"rb");
    CHECK(f && !fseek(f,0,SEEK_END));
    long len = ftell(f);
    CHECK(len > 0 && len < S1_MAX_BYTES);
    rewind(f);
    char *buf = malloc(len+64);
    CHECK(buf && fread(buf,1,len,f) == (size_t)len && !fclose(f));
    memset(buf+len,' ',64);
    for (unsigned i = 0; i <= 64; ++i) {
        compare(buf,len+i,true);
        compare(buf,len+i,false);
        if (i < 64) { memmove(buf+1,buf,len+i); buf[0]=' '; }
    }
    char *s = buf+64;
    static const unsigned char edits[] = {'(',')',' ','\n','"','\\',0,0xff,'-','.','0','x'};
    for (long i = 0; i < len; ++i) {
        compare(s,i,false);
        char old = s[i];
        for (unsigned j = 0; j < sizeof edits; ++j) {
            s[i] = (char)edits[j];
            compare(s,len,false);
        }
        s[i] = old;
    }
    free(buf);
}

int main(int argc, char **argv) {
#ifdef S1_X86
    if (__builtin_cpu_supports("sse2")) masks(sse2);
    if (__builtin_cpu_supports("avx2")) masks(avx2);
#endif
    for (int i = 1; i < argc; ++i) exercise(argv[i]);
    const char *prefix = "(module X (export) (import) (meta key ";
    for (int n = 1; n <= 192; ++n) {
        char buf[512];
        int k = snprintf(buf,sizeof buf,"%s%0*d))%100s",prefix,n,1,"");
        memset(buf+strlen(prefix),'a',n);
        compare(buf,k,false);
        CHECK(parse_scalar(&ref,buf,k));
        buf[strlen(prefix)+n/2]='\0';
        compare(buf,k,false);
    }
    printf("scanner_comparisons=%u\n",cases);
    free(ref.nodes); free(alt.nodes); free(best.nodes);
    return 0;
}
