#define _GNU_SOURCE
#include "simd.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); exit(1); } } while (0)
#define COUNT(x) (sizeof(x)/sizeof((x)[0]))
#define I(op,d,s) {op,d,s,0}
#define BINARY(w,e,op) {MAP,w,e,2,0,1,{I(op,0,1)}}
#define QR(a,b,c,d,k,m) I(ADD,a,b),I(XOR,d,a),{ROL32,d,0,k},I(ADD,c,d),I(XOR,b,c),{ROL32,b,0,m}
enum { COPY128, COPY256, XOR128, XOR256, ADD128, ADD256, SUB128, SUB256,
       BYTEADD, BYTESUB, CLAMP128, CLAMP256, BLEND128, BLEND256, CMP128, CMP256,
       SCAN128, SCAN256, FP128, FP256, FUSED128, FUSED256, DOT128, CHACHA };
static const Program kernels[]={
    [COPY128]={MAP,16,1,1,0,0,{{0}}}, [COPY256]={MAP,32,1,1,0,0,{{0}}},
    [XOR128]=BINARY(16,1,XOR), [XOR256]=BINARY(32,1,XOR),
    [ADD128]=BINARY(16,4,ADD), [ADD256]=BINARY(32,4,ADD),
    [SUB128]=BINARY(16,4,SUB), [SUB256]=BINARY(32,4,SUB),
    [BYTEADD]=BINARY(16,1,ADD), [BYTESUB]=BINARY(32,1,SUB),
    [CLAMP128]={MAP,16,1,3,0,2,{I(MAX8,0,1),I(MIN8,0,2)}},
    [CLAMP256]={MAP,32,1,3,0,2,{I(MAX8,0,1),I(MIN8,0,2)}},
    [BLEND128]={MAP,16,4,3,0,2,{I(AND,0,1),I(OR,0,2)}},
    [BLEND256]={MAP,32,4,3,0,2,{I(AND,0,1),I(OR,0,2)}},
    [CMP128]=BINARY(16,1,EQ8), [CMP256]=BINARY(32,1,EQ8),
    [SCAN128]={MASK,16,1,2,4,1,{I(EQ8,0,1)}},
    [SCAN256]={MASK,32,1,2,0,1,{I(EQ8,0,1)}},
    [FP128]={MAP,16,4,3,0,2,{I(FMUL,0,1),I(FADD,0,2)}},
    [FP256]={MAP,32,4,3,0,2,{I(FMUL,0,1),I(FADD,0,2)}},
    [FUSED128]={MAP,16,4,3,0,1,{{FMA,0,1,2}}},
    [FUSED256]={MAP,32,4,3,0,1,{{FMA,0,1,2}}},
    [DOT128]={DOT,16,4,2,0,2,{I(FMUL,0,1),I(SUM4,0,0)}},
    [CHACHA]={QUARTER,32,4,4,0,12,{QR(0,1,2,3,16,12),QR(0,1,2,3,8,7)}}
};
static Code images[COUNT(kernels)];
static Proof proofs[COUNT(kernels)];

typedef uint32_t U;
typedef uint8_t Byte;
typedef U (*Native)(Byte *,const Byte *,const Byte *,size_t,const Byte *,const Byte *);
static U bits(float x) { U u; memcpy(&u,&x,4); return u; }
static float fp(U u) { float x; memcpy(&x,&u,4); return x; }
static U random_word(void) {
    static U v=2141391;
    v^=v<<13; v^=v>>17; v^=v<<5;
    return v;
}
static U evaluate(const Program *p, Byte *dst, Byte *in[], unsigned n) {
    U mask=0;
    float products[4]={0};
    for (unsigned j=0; j<n; ++j) {
        U v[4]={0};
        for (unsigned s=0; s<p->arity; ++s) memcpy(&v[s],in[s]+p->elem*j,p->elem);
        for (unsigned i=0; i<p->count; ++i) {
            Inst t=p->ops[i];
            U a=v[t.d], b=v[t.s], *d=&v[t.d];
            switch (t.op) {
            case ADD: *d=a+b; break;
            case SUB: *d=a-b; break;
            case XOR: *d=a^b; break;
            case AND: *d=a&b; break;
            case OR: *d=a|b; break;
            case EQ8: *d=a==b ? 255 : 0; break;
            case MAX8: *d=a>b ? a : b; break;
            case MIN8: *d=a<b ? a : b; break;
            case FADD: *d=bits(fp(a)+fp(b)); break;
            case FMUL: *d=bits(fp(a)*fp(b)); break;
            case FMA: *d=bits(__builtin_fmaf(fp(b),fp(v[t.k]),fp(a))); break;
            case SUM4: products[j]=fp(a); break;
            case ROL32: *d=(a<<t.k)|(a>>(32-t.k)); break;
            default: abort();
            }
            if (p->elem==1) *d &= 255;
        }
        if (p->form==MASK) mask|=(v[0]>>7)<<j;
        else if (p->form!=DOT) {
            unsigned outputs=p->form==QUARTER ? 4 : 1;
            for (unsigned s=0;s<outputs;++s)
                memcpy(dst+s*p->width+j*p->elem,&v[s],p->elem);
        }
    }
    if (p->form==DOT) {
        float value=(products[0]+products[2])+(products[1]+products[3]);
        memcpy(dst,&value,4);
    }
    return mask<<p->shift;
}

/* The final valid input byte touches a guard page. An accidental load
 * on the zero-length path or a full-vector tail read faults here. */
static unsigned guard_inputs(Native fn, const Program *p) {
    Byte *page=mmap(NULL,8192,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    CHECK(page!=MAP_FAILED);
    memset(page,1,4096);
    CHECK(!mprotect(page,4096,PROT_READ));
    CHECK(!mprotect(page+4096,4096,PROT_NONE));
    _Alignas(32) Byte out[256], expected[256];
    unsigned tests=0;
    for (unsigned n=0;n<=2*p->width/p->elem+1u;++n) {
        if (p->form!=MAP && n!=p->width/p->elem) continue;
        Byte *last=page+4096-n*p->elem;
        Byte *inputs[]={last,last,last,last};
        memset(out,0xa5,sizeof out); memset(expected,0xa5,sizeof expected);
        U got=fn(out,last,last,n,last,last);
        CHECK(got==evaluate(p,expected,inputs,n));
        CHECK(!memcmp(out,expected,sizeof out));
        ++tests;
    }
    CHECK(!munmap(page,8192));
    return tests;
}

static unsigned differential(unsigned id) {
    const Program *p=&kernels[id];
    const Code *code=&images[id];
    void *mem=mmap(NULL,4096,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    CHECK(mem!=MAP_FAILED);
    memcpy(mem,code->bytes,code->n);
    CHECK(!mprotect(mem,4096,PROT_READ|PROT_EXEC));
    Native fn;
    memcpy(&fn,&mem,sizeof fn);
    unsigned lanes=p->width/p->elem, tests=0;
    unsigned lengths[]={0,1,2,lanes-1,lanes,lanes+1,2*lanes-1,2*lanes,2*lanes+1,3*lanes+5};
    for (unsigned offset=0; offset<32; ++offset) {
        for (unsigned j=0; j<COUNT(lengths); ++j) {
            unsigned n=p->form==MAP ? lengths[j] : lanes;
            _Alignas(32) Byte out[256];
            Byte expected[256], data[4][256], *in[4];
            memset(out,0xa5,sizeof out); memset(expected,0xa5,sizeof expected);
            for (unsigned s=0; s<4; ++s) {
                in[s]=data[s]+(random_word()&31);
                for (unsigned i=0; i<sizeof data[s]; ++i) data[s][i]=(Byte)random_word();
            }
            if (id>=FP128 && id<=DOT128) {
                const U edge[]={0xbf800000,0x3f800001,0x3f7fffff,0x00000001};
                for (unsigned s=0;s<4;++s) for (unsigned i=0;i<n;++i) {
                    U u=i ? bits((float)(int32_t)random_word()*0x1p-24f) : edge[s];
                    if (i==1 && (j&1)) u=0x80000001;
                    memcpy(in[s]+4*i,&u,4);
                }
            }
            if (p->form==MASK || id==CMP128 || id==CMP256) {
                memset(in[1],':',n);
                for (unsigned i=0;i<n;++i) if ((i+offset)%3==0) in[0][i]=':';
            }
            if (p->form==QUARTER) {
                const U vector[]={0x11111111,0x01020304,0x9b8d6f43,0x01234567};
                for (unsigned s=0;s<4;++s) memcpy(in[s],&vector[s],4);
            }
            U want=evaluate(p,expected+offset,in,n);
            U got=fn(out+offset,in[0],in[1],n,in[2],in[3]);
            if (got!=want || memcmp(expected,out,sizeof out)) {
                fprintf(stderr,"native mismatch kernel %u, length %u, offset %u\n",id,n,offset);
                exit(1);
            }
            if (p->form==QUARTER) {
                const U answer[]={0xea2a92f4,0xcb1cf8ce,0x4581472e,0x5881c4bb};
                for (unsigned s=0;s<4;++s) CHECK(!memcmp(out+offset+32*s,&answer[s],4));
            }
            ++tests;
        }
    }
    tests+=guard_inputs(fn,p);
    CHECK(!munmap(mem,4096));
    return tests;
}

static void proof_tests(unsigned id) {
    Proof forged=proofs[id];
    for (unsigned i=0;i<forged.size;++i) for (unsigned bit=0;bit<8;++bit) {
        forged.bytes[i]^=1u<<bit;
        CHECK(!check(&kernels[id],&images[id],&forged));
        forged.bytes[i]^=1u<<bit;
    }
    forged.size++;
    CHECK(!check(&kernels[id],&images[id],&forged));
    Code truncated=images[id];
    for (truncated.n=0;truncated.n<images[id].n;++truncated.n)
        CHECK(!check(&kernels[id],&truncated,&proofs[id]));
}
static unsigned cut(unsigned id, unsigned index) {
    const uint8_t *b=proofs[id].bytes+index*2;
    return b[0]+256*b[1];
}
static unsigned alternatives(void) {
    /* Allocate the AVX vector result in YMM4 instead of YMM0. Neither
     * the source MIR nor the live-out cut offsets need to change. */
    Code saved=images[XOR256];
    unsigned pc=cut(XOR256,1);
    images[XOR256].bytes[pc-1]=0xe1;
    images[XOR256].bytes[pc+3]=0x27;
    CHECK(check(&kernels[XOR256],&images[XOR256],&proofs[XOR256]));
    Proof proof;
    CHECK(prove(&kernels[XOR256],&images[XOR256],&proof));
    unsigned tests=differential(XOR256);
    images[XOR256]=saved;
    return tests;
}
static void invalid(void) {
    Program p=kernels[XOR256];
    Code code=images[XOR256];
    Proof proof=proofs[XOR256];
    p.ops[0].s=7;
    CHECK(!check(&p,&code,&proof));
    p=kernels[XOR256]; p.elem=0;
    CHECK(!check(&p,&code,&proof));
    p=kernels[XOR256]; p.count=17;
    CHECK(!check(&p,&code,&proof));
    p=kernels[XOR256]; p.arity=0;
    CHECK(!check(&p,&code,&proof));
    p=kernels[XOR256]; code.n=sizeof code.bytes+1;
    CHECK(!check(&p,&code,&proof));
    CHECK(!prove(&p,&code,&proof));
}

static unsigned caught;
static void reject(unsigned id, size_t pc, unsigned old, unsigned replacement) {
    Code code=images[id];
    Proof proposal;
    CHECK(pc<code.n && code.bytes[pc]==old && old!=replacement);
    code.bytes[pc]=replacement;
    CHECK(!check(&kernels[id],&code,&proofs[id]));
    CHECK(!prove(&kernels[id],&code,&proposal) && !proposal.size);
    ++caught;
}
static void mutations(void) {
    reject(ADD256,cut(ADD256,1)-2,0xfe,0xfc);       /* wrong lane width */
    reject(XOR256,images[XOR256].n-12,1,2);         /* missing tail iteration */
    reject(XOR256,cut(XOR256,1)-3,0xfd,0xf9);       /* VEX.L */
    reject(XOR256,cut(XOR256,1)-1,0xc1,0xc9);       /* clobber ymm1 */
    reject(SCAN128,cut(SCAN128,0)+6,4,3);           /* mask shifted too little */
    reject(COPY128,cut(COPY128,0)+9,1,2);           /* alignment prologue stride */
    reject(XOR256,cut(XOR256,1)-19,32,31);          /* partial vector permitted */
    reject(CLAMP256,cut(CLAMP256,1)-2,0xda,0xde);   /* swap min for max */
    reject(SUB128,cut(SUB128,1)-2,0xfa,0xfe);       /* add instead of sub */
    reject(FUSED256,cut(FUSED256,1)-1,0xc2,0xc1);  /* wrong multiplier */
    reject(DOT128,cut(DOT128,0)-4,0xb1,0x1b);      /* bad reduction permutation */
    reject(SCAN256,cut(SCAN256,0)+3,0xc0,0xc1);   /* mask of input, not compare */
    reject(BLEND128,cut(BLEND128,1)+3,0x07,0x06); /* overwrite input */
    reject(FP256,cut(FP256,1)-2,0x58,0x59);       /* wrong rounded operator */
}
static double now(void) {
    struct timespec t;
    CHECK(!clock_gettime(CLOCK_MONOTONIC,&t));
    return t.tv_sec+t.tv_nsec*1e-9;
}
static void bench(void) {
    enum { RUNS=10000 };
    Proof proposal;
    double start=now();
    for (unsigned r=0;r<RUNS;++r) for (unsigned i=0;i<COUNT(kernels);++i) {
        CHECK(prove(&kernels[i],&images[i],&proposal));
        CHECK(check(&kernels[i],&images[i],&proposal));
    }
    printf("validations=%zu avg_validate_us=%.6f (prove+replay)\n",RUNS*COUNT(kernels),
           (now()-start)*1e6/(RUNS*COUNT(kernels)));
}
int main(int argc, char **argv) {
    CHECK(__builtin_cpu_supports("avx2") && __builtin_cpu_supports("fma"));
    unsigned trials=0, cert_bytes=0, native_bytes=0;
    for (unsigned i=0;i<COUNT(kernels);++i) {
        CHECK(emit(&kernels[i],&images[i]));
        if (!prove(&kernels[i],&images[i],&proofs[i])) {
            fprintf(stderr,"no proof for kernel %u\n",i);
            return 1;
        }
        CHECK(check(&kernels[i],&images[i],&proofs[i]));
        proof_tests(i);
        trials+=differential(i);
        cert_bytes+=proofs[i].size;
        native_bytes+=images[i].n;
    }
    mutations();
    invalid();
    printf("alternate_register_cases=%u\n",alternatives());
    printf("proven=%zu/%zu caught=%u/14 differential=%u cert_bytes=%u native_bytes=%u\n",
           COUNT(kernels),COUNT(kernels),caught,trials,cert_bytes,native_bytes);
    CHECK(caught==14);
    if (argc==2 && !strcmp(argv[1],"--bench")) bench();
    return 0;
}
