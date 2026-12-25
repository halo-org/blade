#include "proof.h"
#include <stdlib.h>
#include <stdio.h>

#define CHECK(x) do { if (!(x)) { \
    fprintf(stderr,"line %d: %s\n",__LINE__,#x); exit(1); \
} } while (0)

typedef struct { const uint8_t *p; size_t n, chunk; bool error; } Memory;
static int read_bytes(void *ctx, uint8_t *dst, size_t cap) {
    Memory *m = ctx;
    if (!m->n) return m->error ? -1 : 0;
    if (cap > m->chunk) cap = m->chunk;
    if (cap > m->n) cap = m->n;
    memcpy(dst,m->p,cap);
    m->p += cap;
    m->n -= cap;
    return (int)cap;
}
#define INPUT(bytes,n,chunk) (Source){read_bytes,&(Memory){bytes,n,chunk,false}}
#define BUF(bytes) (Buffer){bytes,0,sizeof(bytes)}
static Digest policy(void) { return sha_bytes("verified-only",13); }
static Interface module(char name) {
    return (Interface){.name={name},.manifest=policy(),.exports=1,
        .fn={{"run",8,8,8,4,0,2,16,2}}};
}
static Buffer pack(const Interface *a, Public *p, Buffer buf) {
    CHECK(put_interface(&buf,a));
    CHECK(get_interface(INPUT(buf.data,buf.size,1),p));
    CHECK(same(p->id,sha_bytes(buf.data,buf.size)));
    return buf;
}

/*         A   B
 *        / \   \
 *       C   D   E
 *        \ / \ / \
 *         F   H   G
 *          \ /   /
 *           I   /
 *            \ /
 *             J */
enum { A,B,C,D,E,F,G,H,I,J, MODULES };
#define BIT(x) (1u<<(x))
static const unsigned imports[MODULES] = {
    0,0,BIT(A),BIT(A),BIT(B),BIT(C)|BIT(D),BIT(E),BIT(D)|BIT(E),BIT(F)|BIT(H),BIT(G)|BIT(I)
};
static Receipt cache[MODULES];
static Public api[MODULES];
enum Edit { NONE, PRIVATE, PROOF, SPEC, LAYOUT, RESOURCE };

static unsigned build(int changed, enum Edit edit) {
    unsigned misses = 0;
    for (int i = 0; i < MODULES; ++i) {
        enum Edit change = i == changed ? edit : NONE;
        Interface a = module('A'+i);
        Job job = {.self=api+i,.policy=policy()};
        for (int j = 0; j < i; ++j) if (imports[i] & BIT(j)) {
            a.dep[a.imports++] = (Import){{'A'+j},api[j].id};
            job.dep[job.n++] = api+j;
            a.fn[0].fuel += api[j].api.fn[0].fuel;
        }
        if (change == SPEC) ++a.fn[0].hi;
        if (change == LAYOUT) a.fn[0].stride = 16;
        if (change == RESOURCE) ++a.fn[0].fuel;
        uint8_t iface[1024], proof[1024];
        pack(&a,api+i,BUF(iface));
        Encoder e;
        CHECK(begin_proof(&e,BUF(proof),api[i].id));
        CHECK(step(&e,ARG,0,0));
        for (size_t j = 0; j < job.n; ++j) CHECK(step(&e,CALL,j,0));
        CHECK(step(&e,CONST,0,0) && step(&e,MUL,0,0));
        CHECK(step(&e,CONST,change == PRIVATE,0) && step(&e,ADD,0,0));
        if (change == PROOF) CHECK(step(&e,RANGE,0,1));
        CHECK(step(&e,END,0,0));
        job.body = sha_finish(&e.body);
        Digest id = sha_bytes(proof,e.buf.size);
        if (!cache_hit(cache,MODULES,&job,id)) {
            misses |= BIT(i);
            CHECK(replay(INPUT(proof,e.buf.size,1),&job,cache+i));
            CHECK(same(cache[i].proof,id) && cache_hit(cache,MODULES,&job,id));
        }
    }
    return misses;
}

static int invalidation(void) {
    memset(cache,0,sizeof cache);
    CHECK(build(-1,NONE) == BIT(MODULES)-1);
    CHECK(build(-1,NONE) == 0);
    int passed = 2;
    for (int i = 0; i < MODULES; ++i) {
        unsigned closure = BIT(i);
        for (int j = i+1; j < MODULES; ++j) if (imports[j] & closure) closure |= BIT(j);
        for (enum Edit e = PRIVATE; e <= RESOURCE; ++e) {
            unsigned want = e == PRIVATE || e == PROOF ? BIT(i) : closure;
            CHECK(build(i,e) == want);
            CHECK(build(i,e) == 0);
            CHECK(build(-1,NONE) == want);
            passed += 3;
        }
    }
    return passed;
}

typedef struct { Rule op; Word x,y; } Instruction;
static bool run(Interface a, Instruction code[], size_t n) {
    uint8_t iface[512], proof[512];
    Public p;
    pack(&a,&p,BUF(iface));
    Encoder e;
    CHECK(begin_proof(&e,BUF(proof),p.id));
    for (size_t i = 0; i < n; ++i) CHECK(step(&e,code[i].op,code[i].x,code[i].y));
    Job j = {.self=&p,.policy=policy(),.body=sha_finish(&e.body)};
    Receipt r;
    return replay(INPUT(proof,e.buf.size,3),&j,&r);
}
#define RUN(a,...) run(a,(Instruction[]){__VA_ARGS__},sizeof((Instruction[]){__VA_ARGS__})/sizeof(Instruction))
#define OP(o) {o,0,0}
#define VAL(x) {CONST,x,0}
static void rules(void) {
    Interface a = module('X');
    CHECK(RUN(a,VAL(3),OP(DUP),OP(SUB),OP(END)));
    CHECK(!RUN(a,OP(DUP),OP(END)));
    CHECK(!RUN(a,OP(ADD),OP(END)));
    CHECK(!RUN(a,OP(ARG),OP(END)));
    CHECK(!RUN(a,OP(ARG),{RANGE,0,1},OP(END)));
    CHECK(!RUN(a,VAL(0),VAL(1),OP(SUB),OP(END)));
    CHECK(!RUN(a,VAL(0),VAL(1),OP(END)));
    CHECK(!RUN(a,VAL(0),OP(CALL),OP(END)));
    CHECK(!RUN(a,VAL(UINT64_MAX),VAL(1),OP(ADD),OP(END)));
    CHECK(!RUN(a,VAL(UINT64_MAX),VAL(2),OP(MUL),OP(END)));
    a.fn[0].hi = UINT64_MAX;
    CHECK(RUN(a,VAL(UINT64_MAX),OP(END)));
    a.fn[0].width = 1;
    a.fn[0].align = 1;
    a.fn[0].hi = 255;
    CHECK(RUN(a,OP(ARG),OP(DUP),OP(MUL),OP(END)));
    CHECK(!RUN(a,VAL(128),VAL(2),OP(MUL),OP(END)));
    CHECK(!RUN(a,VAL(256),OP(END)));
    a.fn[0].stack = 1;
    CHECK(!RUN(a,VAL(0),OP(DUP),OP(ADD),OP(END)));
    a.fn[0].stack = 2;
    a.fn[0].fuel = 2;
    CHECK(!RUN(a,VAL(0),OP(DUP),OP(ADD),OP(END)));
    a.exports = 2;
    a.fn[1] = a.fn[0];
    strcpy(a.fn[1].name,"second");
    CHECK(RUN(a,VAL(1),OP(END),VAL(2),OP(END)));
    CHECK(!RUN(a,VAL(1),OP(END)));
}

static void erasure(void) {
    uint8_t iface[512], proof[512];
    Public p;
    Interface a = module('X');
    pack(&a,&p,BUF(iface));
    Job j = {.self=&p,.policy=policy()};
    Receipt cached, changed;
    Encoder e;
    CHECK(begin_proof(&e,BUF(proof),p.id));
    CHECK(step(&e,CONST,1,0) && step(&e,END,0,0));
    j.body = sha_finish(&e.body);
    CHECK(replay(INPUT(proof,e.buf.size,2),&j,&cached));
    CHECK(begin_proof(&e,BUF(proof),p.id));
    CHECK(step(&e,CONST,1,0) && step(&e,RANGE,0,2) && step(&e,END,0,0));
    CHECK(same(j.body,sha_finish(&e.body)));
    Digest id = sha_bytes(proof,e.buf.size);
    CHECK(!cache_hit(&cached,1,&j,id));
    for (size_t chunk = 1; chunk <= e.buf.size+1; ++chunk) {
        CHECK(replay(INPUT(proof,e.buf.size,chunk),&j,&changed));
        CHECK(!same(changed.key,cached.key) && cache_hit(&changed,1,&j,id));
    }
}

static void malformed(void) {
    uint8_t iface[512],proof[512];
    Public p, q;
    Interface a = module('X');
    Buffer buf = pack(&a,&p,BUF(iface));
    for (size_t i = 0; i < buf.size; ++i) CHECK(!get_interface(INPUT(iface,i,1),&q));
    iface[buf.size] = 0;
    CHECK(!get_interface(INPUT(iface,buf.size+1,2),&q));
    iface[5] = 0;
    CHECK(!get_interface(INPUT(iface,buf.size,1),&q));
    iface[5] = 'X';
    iface[3] = 2;
    CHECK(!get_interface(INPUT(iface,buf.size,1),&q));
    iface[3] = 1;
    memmove(iface+6,iface+5,buf.size-5);
    iface[4] = 129; iface[5] = 0; /* noncanonical name length */
    CHECK(!get_interface(INPUT(iface,buf.size+1,1),&q));
    memmove(iface+5,iface+6,buf.size-5);
    iface[4] = NAMES;
    CHECK(!get_interface(INPUT(iface,buf.size,1),&q));
    CHECK(!put_interface(&(Buffer){iface,0,10},&a));
    a.fn[0].align = 3;
    CHECK(!put_interface(&BUF(iface),&a));
    a.fn[0].align = 1;
    a.exports = 2;
    a.fn[1] = a.fn[0];
    CHECK(!put_interface(&BUF(iface),&a));
    a.exports = 1;
    a.imports = 2;
    strcpy(a.dep[0].name,"Z");
    strcpy(a.dep[1].name,"A");
    CHECK(!put_interface(&BUF(iface),&a));

    Encoder e;
    Receipt ok, bad;
    CHECK(begin_proof(&e,BUF(proof),p.id) && step(&e,CONST,1,0) && step(&e,END,0,0));
    Job j = {.self=&p,.policy=policy(),.body=sha_finish(&e.body)};
    size_t size = e.buf.size;
    CHECK(replay(INPUT(proof,size,1),&j,&ok));
    CHECK(cache_hit(&ok,1,&j,ok.proof));
    for (size_t i = 0; i < size; ++i) {
        CHECK(!replay(INPUT(proof,i,1),&j,&bad) && !bad.valid);
        proof[i] ^= 128;
        CHECK(!replay(INPUT(proof,size,2),&j,&bad));
        proof[i] ^= 128;
    }
    Memory m = {proof,size,2,true};
    CHECK(!replay((Source){read_bytes,&m},&j,&bad));
    proof[size] = 0;
    CHECK(!replay(INPUT(proof,size+1,4096),&j,&bad));
    j.policy.bytes[0] ^= 1;
    CHECK(!replay(INPUT(proof,size,1),&j,&bad) && !cache_hit(&ok,1,&j,ok.proof));
    j.policy = policy();
    j.body.bytes[0] ^= 1;
    CHECK(!replay(INPUT(proof,size,1),&j,&bad) && !cache_hit(&ok,1,&j,ok.proof));
    j.body.bytes[0] ^= 1;
    proof[37] = 129; /* overlong encoding of 1 */
    CHECK(!replay(INPUT(proof,size+1,1),&j,&bad));
    memset(proof+37,0x80,9); proof[46] = 2; proof[47] = END;
    CHECK(!replay(INPUT(proof,48,1),&j,&bad));
    proof[36] = 127;
    CHECK(!replay(INPUT(proof,48,1),&j,&bad));
}

static void imported(void) {
    uint8_t iface[512], proof[512];
    Public caller, callee;
    Interface a = module('X'), b = module('Y');
    pack(&b,&callee,BUF(iface));
    a.imports = 1;
    a.dep[0] = (Import){"Y",callee.id};
    a.fn[0].fuel = 18;
    Job j = {.self=&caller,.dep={&callee},.n=1,.policy=policy()};
    for (int i = 0; i < 8; ++i) {
        a.fn[0].fuel = i == 1 ? 17 : 18;
        a.fn[0].input = i == 2 ? 5 : 4;
        a.fn[0].stack = i == 3 ? 1 : 2;
        pack(&a,&caller,BUF(iface));
        Encoder e;
        CHECK(begin_proof(&e,BUF(proof),caller.id));
        CHECK(step(&e,ARG,0,0) && step(&e,CALL,i == 4,i == 5) && step(&e,END,0,0));
        j.body = sha_finish(&e.body);
        j.n = i == 6 ? 0 : 1;
        if (i == 7) callee.id.bytes[0] ^= 1;
        Receipt r;
        CHECK(replay(INPUT(proof,e.buf.size,2),&j,&r) == (i == 0));
    }
}

/* Aggregate of the 4097 SHA-256 hex lines independently generated for
 * byte prefixes 0..4096. Exercise both one-shot and 17-byte updates. */
static void digests(void) {
    static const char expected[] = "e3543a2f2575bf555e984214c2bf0e81584400a9781c1615f5a7877fd7adb6ed";
    const char hex[] = "0123456789abcdef";
    uint8_t b[4096];
    for (size_t i=0; i<sizeof b; ++i) b[i]=(uint8_t)i;
    SHA256 lines;
    sha_init(&lines);
    for (size_t n=0; n<=sizeof b; ++n) {
        SHA256 s;
        sha_init(&s);
        for (size_t i=0; i<n; i+=17) sha_write(&s,b+i,n-i>17 ? 17 : n-i);
        Digest d=sha_finish(&s);
        CHECK(same(d,sha_bytes(b,n)));
        char line[65];
        for (unsigned k=0; k<32; ++k) {
            line[2*k]=hex[d.bytes[k]>>4];
            line[2*k+1]=hex[d.bytes[k]&15];
        }
        line[64]='\n';
        sha_write(&lines,line,sizeof line);
    }
    Digest d=sha_finish(&lines);
    for (unsigned i=0; i<32; ++i) {
        CHECK(hex[d.bytes[i]>>4]==expected[2*i]);
        CHECK(hex[d.bytes[i]&15]==expected[2*i+1]);
    }
}

int main(void) {
    digests();
    malformed();
    rules();
    imported();
    erasure();
    int passed=invalidation();
    CHECK(passed==152);
    printf("dag_checks_passed=%d\n",passed);
    return 0;
}
