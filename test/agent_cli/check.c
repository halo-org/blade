#define _POSIX_C_SOURCE 200809L
#include "agent.h"
#include "fixtures.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); exit(1); } } while (0)
#define LEN(a) (sizeof(a)/sizeof((a)[0]))
#define OUTPUT(a) (Buffer){a,0,sizeof(a)}

static Unit u[MODULES];
static Artifact obj[MODULES];
static Plan p;
static Cache cache;
static Report report;
static Failure failure;
static unsigned tests;
static size_t diagnostic_bytes;

static bool load(unsigned i, const char *text) {
    return parse(&u[i],(const uint8_t *)text,strlen(text));
}

static void golden(Query q, bool sexpr, const char *expected) {
    uint8_t bytes[2048];
    Buffer out=OUTPUT(bytes);
    for (unsigned repeat=0; repeat<2; ++repeat) {
        memset(bytes,repeat?0x55:0xaa,sizeof bytes);
        out.size=0;
        CHECK(emit(&out,sexpr,q,&p,&failure,&report));
        CHECK(out.size==strlen(expected) && !memcmp(out.data,expected,out.size));
    }
    if (q==DIAG && !sexpr) diagnostic_bytes+=out.size;
    out.cap=out.size-1;
    out.size=0;
    CHECK(!emit(&out,sexpr,q,&p,&failure,&report) && !out.size);
    ++tests;
}

static void diagnostics(void) {
    for (size_t j=0; j<LEN(fixtures); ++j) {
        CHECK(load(0,fixtures[j].src));
        CHECK(plan(&p,u,1,"x86_64-linux") && solve(u,&failure) && failure.code);
        golden(DIAG,false,fixtures[j].diag);
        golden(GOAL,false,fixtures[j].goal);
    }
    CHECK(load(0,fixtures[0].src) && plan(&p,u,1,"wasm32") && solve(u,&failure));
    golden(DIAG,true,"(:at (33 38) :code \"overflow\" :in (:x 248) :m \"Add\" :need (\"256<=255\") :v 1 :vc \"x+8<=255\")\n");
    CHECK(load(0,"module A\narg x 0 8\nrequire x < 5\nreturn x\nensure result < 5\n"));
    CHECK(plan(&p,u,1,"wasm32") && solve(u,&failure) && !failure.code);
    golden(GOAL,false,"{\"m\":\"A\",\"v\":1,\"vc\":null}\n");
    golden(TYPE,false,"{\"m\":\"A\",\"type\":{\"args\":[[\"x\",0,8]],\"post\":[\"result<5\"],\"pre\":[\"x<5\"],\"ret\":\"u8\"},\"v\":1}\n");
    golden(BOUNDS,false,"{\"bounds\":{\"cases\":9,\"steps\":2,\"u8\":2},\"m\":\"A\",\"v\":1}\n");
    golden(EFFECTS,true,"(:effects () :m \"A\" :v 1)\n");
    CHECK(!lower(&p,obj)); /* no claim that BPF/1 certifies preconditions */
    CHECK(load(0,"module E\narg x 0 3\nrequire x > 4\nreturn x") && !solve(u,&failure));
    ++tests;
    const char *bad[]={"", "module X", "module X\nreturn 256", "module X\nreturn y",
        "module X\narg x 2 1\nreturn x", "module X\neffect other\nreturn 0",
        "module X\nlet a = a + 1\nreturn a", "module X\nreturn 1\nreturn 2",
        "module X\narg x 0 255\narg y 0 255\narg z 0 1\nreturn 1",
        "module X\narg a 0 1\narg a 0 1\nreturn a",
        "module \xed\xa0\x80\nreturn 0", "module \xc0\x80\nreturn 0",
        "module \xf4\x90\x80\x80\nreturn 0", "module \xe2\nreturn 0"};
    for (size_t i=0; i<LEN(bad); ++i) { CHECK(!load(0,bad[i])); ++tests; }
}

/* Root J reaches all nine other modules. Deliberately pass
 * dependencies in reverse lexical order to exercise canonical ordering. */
static const char *imports[]={"","","A","A","B","DC","E","ED","HF","IG"};
static unsigned slot(char id) { return (unsigned)('J'-id); }
static void module(char id, unsigned max, unsigned delta, const char *trust) {
    char text[512];
    int n=snprintf(text,sizeof text,"module %c\n%s",id,trust);
    for (const char *s=imports[id-'A']; *s; ++s)
        n+=snprintf(text+n,sizeof text-(size_t)n,"import %c\n",*s);
    snprintf(text+n,sizeof text-(size_t)n,"arg x 0 %u\nlet y = x + %u\nreturn y\n",max,delta);
    CHECK(load(slot(id),text));
}
static void graph(void) {
    for (char c='A'; c<='J'; ++c)
        module(c,5,1,c=='A' ? "effect read\naxiom hw.timer\n" :
                     c=='B' ? "effect io\neffect read\naxiom ffi.input\n" : "");
}
static void build(const char *target) {
    CHECK(plan(&p,u,10,target) && lower(&p,obj));
}
static void expect(const char *miss) {
    CHECK(verify(&p,obj,&cache,&report));
    for (unsigned j=0; j<p.n; ++j)
        CHECK(report.hit[j]==(strchr(miss,u[j].name[0])==NULL));
    ++tests;
}

static void invalidation(void) {
    graph(); build("wasm32");
    expect("ABCDEFGHIJ"); expect("");
    golden(EFFECTS,false,"{\"effects\":[\"io\",\"read\"],\"m\":\"J\",\"v\":1}\n");
    golden(CACHE,true,"(:cache (:A \"hit\" :B \"hit\" :C \"hit\" :D \"hit\" :E \"hit\" :F \"hit\" :G \"hit\" :H \"hit\" :I \"hit\" :J \"hit\") :m \"J\" :v 1)\n");
    uint8_t bytes[2048]={0};
    Buffer manifest=OUTPUT(bytes);
    CHECK(emit(&manifest,false,MANIFEST,&p,NULL,NULL));
    CHECK(strstr((char *)bytes,"\"A\":[\"hw.timer\"],\"B\":[\"ffi.input\"]"));
    CHECK(strstr((char *)bytes,"\"@target\":[\"ffi.wasm.invoke\",\"isa.wasm.i32_const\"]"));
    Unit tmp=u[1]; u[1]=u[9]; u[9]=tmp;
    build("wasm32"); expect("");
    golden(MANIFEST,false,(char *)bytes);
    graph();
    module('A',5,2,"effect read\naxiom hw.timer\n");
    build("wasm32"); expect("A"); /* private program only */
    module('A',6,2,"effect read\naxiom hw.timer\n");
    build("wasm32"); expect("ACDFHIJ");
    module('B',7,1,"effect io\neffect read\naxiom ffi.input\n");
    build("wasm32"); expect("BEGHIJ");
    module('B',7,1,"effect io\neffect read\naxiom ffi.changed\n");
    build("wasm32"); expect("ABCDEFGHIJ");
    build("freestanding"); expect("ABCDEFGHIJ"); expect("");
    /* No receipt publication on a failure in the last module. */
    module('D',5,2,""); build("freestanding");
    obj[0].proof[obj[0].np-1]=DUP;
    CHECK(!verify(&p,obj,&cache,&report));
    obj[0].proof[obj[0].np-1]=END;
    expect("D");
    for (unsigned i=0; i<10; ++i) {
        Artifact *a=obj+i;
        a->iface[a->ni-1]^=1;
        CHECK(!verify(&p,obj,&cache,&report));
        a->iface[a->ni-1]^=1;
        --a->np;
        CHECK(!verify(&p,obj,&cache,&report));
        ++a->np;
        a->proof[a->np-3]^=1; /* different but still well-typed CONST */
        CHECK(!verify(&p,obj,&cache,&report));
        a->proof[a->np-3]^=1;
        ++tests;
    }
    expect("");
    CHECK(load(1,"module I\nimport J\nreturn 0") && !plan(&p,u,10,"wasm32"));
    CHECK(load(1,"module J\nreturn 0") && !plan(&p,u,10,"wasm32"));
    CHECK(load(1,"module I\nimport Z\nreturn 0") && !plan(&p,u,10,"wasm32"));
    CHECK(load(0,"module X\nreturn 0") && !plan(&p,u,10,"wasm32"));
    ++tests;
}

typedef struct { uint8_t *p; size_t left; } Cursor;
static int one(void *ctx, uint8_t *dst, size_t cap) {
    Cursor *c=ctx;
    if (!c->left || !cap) return 0;
    *dst=*c->p++; --c->left;
    return 1;
}
static void streaming(void) {
    CHECK(load(0,"module T\narg x 0 4\nlet q = x * 4\nlet r = q + 199\nreturn r"));
    CHECK(plan(&p,u,1,"wasm32") && lower(&p,obj));
    Public api;
    Cursor b={obj->iface,obj->ni}, r={obj->proof,obj->np};
    CHECK(get_interface((Source){one,&b},&api) && !b.left && same(api.id,p.expected[0]));
    Receipt ok;
    Job job={.self=&api,.policy=p.policy,.body=p.body[0]};
    CHECK(replay((Source){one,&r},&job,&ok) && !r.left);
    CHECK(cache_hit(&ok,1,&job,sha_bytes(obj->proof,obj->np)));
    for (size_t n=0; n<obj->np; ++n) {
        r=(Cursor){obj->proof,n};
        CHECK(!replay((Source){one,&r},&job,&ok) && !ok.valid);
    }
    for (size_t n=0; n<obj->ni; ++n) {
        b=(Cursor){obj->iface,n};
        CHECK(!get_interface((Source){one,&b},&api));
    }
    ++tests;
}

static uint64_t ns(void) {
    struct timespec t;
    CHECK(!clock_gettime(CLOCK_MONOTONIC,&t));
    return (uint64_t)t.tv_sec*1000000000+t.tv_nsec;
}
static void benchmark(void) {
    graph(); build("wasm32");
    CHECK(verify(&p,obj,&cache,&report));
    uint64_t times[9];
    enum { ROUNDS=1000 };
    for (unsigned j=0; j<LEN(times); ++j) {
        uint64_t start=ns();
        for (unsigned i=0; i<ROUNDS; ++i) CHECK(verify(&p,obj,&cache,&report));
        uint64_t elapsed=ns()-start;
        for (unsigned i=0; i<10; ++i) CHECK(report.hit[i]);
        unsigned k=j;
        while (k && elapsed<times[k-1]) { times[k]=times[k-1]; --k; }
        times[k]=elapsed;
    }
    printf("cache_hit_us=%.6f\n",times[4]/(1000.0*10*ROUNDS));
}

int main(int argc, char **argv) {
    diagnostics(); invalidation(); streaming();
    CHECK(tests >= 76);
    printf("c_tests_passed=%u\navg_diag_bytes=%.6f\n",tests,(double)diagnostic_bytes/LEN(fixtures));
    if (argc==2 && !strcmp(argv[1],"bench")) benchmark();
    return 0;
}
