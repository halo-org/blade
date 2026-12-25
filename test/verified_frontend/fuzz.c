#define _POSIX_C_SOURCE 200809L
#include "front.h"
#include "s1.h"
#include <stdlib.h>

static Ast a, b;
static Tree reference;
static unsigned cases, passed;
static uint32_t state = 0x0b1ade;
static unsigned pick(unsigned n) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state % n;
}
static void require(bool ok, const char *what) {
    if (!ok) {
        fprintf(stderr,"case %u rng %#x: %s\n", cases, state, what);
        exit(1);
    }
}
static void *space(size_t size) {
    void *p = malloc(size ? size : 1);
    require(p != NULL, "test memory");
    return p;
}

// Compare against the grammar tool's hand-written scanner and implicit-close AST.
static void compare_reference(void) {
    uint32_t count=0, depth=0, end[S1_MAX_DEPTH], boundary[S1_MAX_DEPTH];
    for (uint32_t i=0; i<a.count; ++i) {
        Event e=a.events[i];
        require(e.pos <= a.bytes && e.len && e.len <= a.bytes-e.pos, "bad span");
        if (e.token == CLOSE) {
            require(depth && end[depth-1] == count && boundary[depth-1] == i+1,"subtree");
            --depth;
            continue;
        }
        require(count < reference.count,"extra event");
        Node node=reference.nodes[count++];
        require(node.pos==e.pos && node.len==e.len && node.rule==e.token,"node mismatch");
        if (node.flat != node.len) {
            require(depth < S1_MAX_DEPTH,"depth");
            end[depth]=node.end;
            boundary[depth++]=e.end;
        } else require(e.end==i+1,"leaf end");
    }
    require(!depth && count==reference.count,"incomplete tree");
}

static void reparse(const unsigned char *text, size_t n) {
    require(front(&b,text,n) && a.count==b.count,"rejected formatting");
    for (uint32_t i=0; i<a.count; ++i) {
        Event x=a.events[i], y=b.events[i];
        require(x.token==y.token && x.end==y.end && x.len==y.len &&
                !memcmp(a.text+x.pos,b.text+y.pos,x.len),"round trip");
    }
}

static void exercise(const unsigned char *buf, size_t n, int expected) {
    ++cases;
    // Give ASan a redzone at the actual EOF, including truncations.
    unsigned char *src=space(n);
    memcpy(src,buf,n);
    bool accepted=front(&a,src,n);
    require(accepted == parse(&reference,(const char *)src,n),"acceptance disagreement");
    if (expected >= 0) require(accepted == (bool)expected,"wrong verdict");
    if (accepted) {
        compare_reference();
        unsigned char *dst=space(n);
        require(n && !compact(&a,dst,n-1),"undersized output accepted");
        size_t len=compact(&a,dst,n);
        require(len && len<=n,"expanded input");
        dst=realloc(dst,len);
        require(dst != NULL,"shrink");
        reparse(dst,len);
        unsigned char *again=space(len);
        require(compact(&b,again,len)==len && !memcmp(dst,again,len),"not idempotent");
        free(again);
        free(dst);

        // Also exercise the original pretty printer, including wrapping.
        char *pretty=NULL;
        size_t size=0;
        FILE *f=open_memstream(&pretty,&size);
        require(f != NULL,"stream");
        format(&reference,f,false);
        require(!fclose(f),"format error");
        reparse((const unsigned char *)pretty,size);
        free(pretty);
        ++passed;
    }
    free(src);
}

static const char prefix[]="(module M(export)(import)(const K u32 ";
static size_t nested(unsigned char *dst, unsigned depth, const char *atom) {
    unsigned char *p=dst;
    memcpy(p,prefix,sizeof prefix-1);
    p+=sizeof prefix-1;
    for (unsigned i=0;i<depth;++i) { memcpy(p,"(f ",3); p+=3; }
    memcpy(p,atom,strlen(atom));
    p+=strlen(atom);
    memset(p,')',depth+2);
    return p-dst+depth+2;
}

int main(int argc,char **argv) {
    enum { SIZE=8192, TOTAL=500000 };
    require(argc>1,"need canonical grammar examples");
    unsigned examples=(unsigned)argc-1;
    unsigned char (*seeds)[SIZE]=space(examples*sizeof *seeds), buf[SIZE+1];
    size_t *sizes=space(examples*sizeof *sizes);
    for (unsigned i=0;i<examples;++i) {
        FILE *f=fopen(argv[i+1],"rb");
        require(f!=NULL,"open example");
        sizes[i]=fread(seeds[i],1,SIZE,f);
        require(sizes[i] && feof(f) && !ferror(f),"example size");
        fclose(f);
        exercise(seeds[i],sizes[i],1);
    }
    require(!front(&a,NULL,S1_MAX_BYTES+1u),"oversize guard");
    exercise(buf,0,0);
    exercise(buf,nested(buf,S1_MAX_DEPTH-2,"42"),1);
    exercise(buf,nested(buf,S1_MAX_DEPTH-1,"42"),0);
    unsigned char *large=space(S1_MAX_BYTES);
    exercise(large,nested(large,100000,"42"),0);
    memset(large,')',100000);
    exercise(large,100000,0);
    for (unsigned c=0;c<256;++c) {
        for (unsigned k=0;k<4;++k) {
            size_t n=nested(buf,0,"\"xxx\"");
            buf[sizeof prefix+k]=c;
            exercise(buf,n,-1);
        }
    }
    const char *atoms[]={"0","0xCAfe","1234","a_b.c-8","true","false","\"\"",
                         "\"a ( \\\" \\n)\"","(+ 1 2)","(== x 0)","(not false)"};
    const char chars[]="()\"\\\n\t\r ;_+0129x!aA-";
    while (cases<TOTAL-1) {
        unsigned mode=pick(16), k=pick(examples);
        size_t n;
        if (mode<4) {
            n=pick(513);
            for (size_t i=0;i<n;++i) buf[i]=mode<2 ? pick(256) : (unsigned char)chars[pick(sizeof chars)];
        } else if (mode<10) {
            n=sizes[k];
            memcpy(buf,seeds[k],n);
            unsigned p=pick(n);
            switch (mode) {
                case 4: n=p; break;
                case 5: buf[p]=0; break;
                case 6: memset(buf+p,')',n-p); break;
                case 7: memmove(buf+p,buf+p+1,n-p-1); --n; break;
                case 8: memmove(buf+p+1,buf+p,n-p); buf[p]='('; ++n; break;
                default: buf[p]=pick(256); break;
            }
        } else {
            const char *atom=atoms[pick(sizeof atoms/sizeof *atoms)];
            n=nested(buf,pick(33),atom);
            if (mode==10) n=pick(n);
            if (mode==11) buf[pick(n)]=92;
            if (mode==12) buf[pick(n)]=34;
        }
        exercise(buf,n,mode>=13 ? 1 : -1);
    }
    size_t len=nested(large,1,"0");
    memset(large+len,' ',S1_MAX_BYTES-len);
    exercise(large,S1_MAX_BYTES,1);
    free(large); free(sizes); free(seeds);
    free(a.events); free(b.events); free(reference.nodes);
    printf("fuzz_inputs=%u fuzz_failures=0 roundtrip_cases_passed=%u\n",cases,passed);
    return 0;
}
