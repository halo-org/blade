#define _POSIX_C_SOURCE 200809L
#include "proof.h"
#include <assert.h>
#include <stdio.h>
#include <time.h>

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
static void show(Digest d) {
    for (int i = 0; i < 32; ++i) printf("%02x",d.bytes[i]);
}
static void save(const char *file, Buffer b) {
    FILE *fp = fopen(file,"wb");
    assert(fp && fwrite(b.data,1,b.size,fp) == b.size && fclose(fp) == 0);
}

static Digest policy(void) { return sha_bytes("verified-only",13); }
static Interface module(char name) {
    return (Interface){.name={name},.manifest=policy(),.exports=1,
        .fn={{"run",8,8,8,4,0,2,16,2}}};
}
static Buffer pack(const Interface *a, Public *p, Buffer buf) {
    assert(put_interface(&buf,a));
    assert(get_interface(INPUT(buf.data,buf.size,1),p));
    assert(same(p->id,sha_bytes(buf.data,buf.size)));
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

static unsigned build(int changed, enum Edit edit, bool write_files) {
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
        Buffer wire = pack(&a,api+i,BUF(iface));
        Encoder e;
        assert(begin_proof(&e,BUF(proof),api[i].id));
        assert(step(&e,ARG,0,0));
        for (size_t j = 0; j < job.n; ++j) assert(step(&e,CALL,j,0));
        assert(step(&e,CONST,0,0) && step(&e,MUL,0,0));
        assert(step(&e,CONST,change == PRIVATE,0) && step(&e,ADD,0,0));
        if (change == PROOF) assert(step(&e,RANGE,0,1));
        assert(step(&e,END,0,0));
        job.body = sha_finish(&e.body);
        Digest id = sha_bytes(proof,e.buf.size);
        if (!cache_hit(cache,MODULES,&job,id)) {
            misses |= BIT(i);
            assert(replay(INPUT(proof,e.buf.size,1),&job,cache+i));
            assert(same(cache[i].proof,id) && cache_hit(cache,MODULES,&job,id));
        }
        if (write_files && i == A) save("A.biface",wire);
        if (write_files && i == D) {
            save("D.biface",wire); save("D.bproof",e.buf);
            show(job.policy); putchar(' '); show(job.body); putchar('\n');
        }
    }
    return misses;
}

static int invalidation(void) {
    memset(cache,0,sizeof cache);
    assert(build(-1,NONE,false) == BIT(MODULES)-1);
    assert(build(-1,NONE,false) == 0);
    int passed = 2;
    for (int i = 0; i < MODULES; ++i) {
        unsigned closure = BIT(i);
        for (int j = i+1; j < MODULES; ++j) if (imports[j] & closure) closure |= BIT(j);
        for (enum Edit e = PRIVATE; e <= RESOURCE; ++e) {
            unsigned want = e == PRIVATE || e == PROOF ? BIT(i) : closure;
            assert(build(i,e,false) == want);
            assert(build(i,e,false) == 0);
            assert(build(-1,NONE,false) == want);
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
    assert(begin_proof(&e,BUF(proof),p.id));
    for (size_t i = 0; i < n; ++i) assert(step(&e,code[i].op,code[i].x,code[i].y));
    Job j = {.self=&p,.policy=policy(),.body=sha_finish(&e.body)};
    Receipt r;
    return replay(INPUT(proof,e.buf.size,3),&j,&r);
}
#define RUN(a,...) run(a,(Instruction[]){__VA_ARGS__},sizeof((Instruction[]){__VA_ARGS__})/sizeof(Instruction))
#define OP(o) {o,0,0}
#define VAL(x) {CONST,x,0}
static void rules(void) {
    Interface a = module('X');
    assert(RUN(a,VAL(3),OP(DUP),OP(SUB),OP(END)));
    assert(!RUN(a,OP(DUP),OP(END)));
    assert(!RUN(a,OP(ADD),OP(END)));
    assert(!RUN(a,OP(ARG),OP(END)));
    assert(!RUN(a,OP(ARG),{RANGE,0,1},OP(END)));
    assert(!RUN(a,VAL(0),VAL(1),OP(SUB),OP(END)));
    assert(!RUN(a,VAL(0),VAL(1),OP(END)));
    assert(!RUN(a,VAL(0),OP(CALL),OP(END)));
    assert(!RUN(a,VAL(UINT64_MAX),VAL(1),OP(ADD),OP(END)));
    assert(!RUN(a,VAL(UINT64_MAX),VAL(2),OP(MUL),OP(END)));
    a.fn[0].hi = UINT64_MAX;
    assert(RUN(a,VAL(UINT64_MAX),OP(END)));
    a.fn[0].width = 1;
    a.fn[0].align = 1;
    a.fn[0].hi = 255;
    assert(RUN(a,OP(ARG),OP(DUP),OP(MUL),OP(END)));
    assert(!RUN(a,VAL(128),VAL(2),OP(MUL),OP(END)));
    assert(!RUN(a,VAL(256),OP(END)));
    a.fn[0].stack = 1;
    assert(!RUN(a,VAL(0),OP(DUP),OP(ADD),OP(END)));
    a.fn[0].stack = 2;
    a.fn[0].fuel = 2;
    assert(!RUN(a,VAL(0),OP(DUP),OP(ADD),OP(END)));
    a.exports = 2;
    a.fn[1] = a.fn[0];
    strcpy(a.fn[1].name,"second");
    assert(RUN(a,VAL(1),OP(END),VAL(2),OP(END)));
    assert(!RUN(a,VAL(1),OP(END)));
}

static void erasure(void) {
    uint8_t iface[512], proof[512];
    Public p;
    Interface a = module('X');
    pack(&a,&p,BUF(iface));
    Job j = {.self=&p,.policy=policy()};
    Receipt cached, changed;
    Encoder e;
    assert(begin_proof(&e,BUF(proof),p.id));
    assert(step(&e,CONST,1,0) && step(&e,END,0,0));
    j.body = sha_finish(&e.body);
    assert(replay(INPUT(proof,e.buf.size,2),&j,&cached));
    assert(begin_proof(&e,BUF(proof),p.id));
    assert(step(&e,CONST,1,0) && step(&e,RANGE,0,2) && step(&e,END,0,0));
    assert(same(j.body,sha_finish(&e.body)));
    Digest id = sha_bytes(proof,e.buf.size);
    assert(!cache_hit(&cached,1,&j,id));
    for (size_t chunk = 1; chunk <= e.buf.size+1; ++chunk) {
        assert(replay(INPUT(proof,e.buf.size,chunk),&j,&changed));
        assert(!same(changed.key,cached.key) && cache_hit(&changed,1,&j,id));
    }
}

static void malformed(void) {
    uint8_t iface[512],proof[512];
    Public p, q;
    Interface a = module('X');
    Buffer buf = pack(&a,&p,BUF(iface));
    for (size_t i = 0; i < buf.size; ++i) assert(!get_interface(INPUT(iface,i,1),&q));
    iface[buf.size] = 0;
    assert(!get_interface(INPUT(iface,buf.size+1,2),&q));
    iface[5] = 0;
    assert(!get_interface(INPUT(iface,buf.size,1),&q));
    iface[5] = 'X';
    iface[3] = 2;
    assert(!get_interface(INPUT(iface,buf.size,1),&q));
    iface[3] = 1;
    memmove(iface+6,iface+5,buf.size-5);
    iface[4] = 129; iface[5] = 0; /* noncanonical name length */
    assert(!get_interface(INPUT(iface,buf.size+1,1),&q));
    memmove(iface+5,iface+6,buf.size-5);
    iface[4] = NAMES;
    assert(!get_interface(INPUT(iface,buf.size,1),&q));
    assert(!put_interface(&(Buffer){iface,0,10},&a));
    a.fn[0].align = 3;
    assert(!put_interface(&BUF(iface),&a));
    a.fn[0].align = 1;
    a.exports = 2;
    a.fn[1] = a.fn[0];
    assert(!put_interface(&BUF(iface),&a));
    a.exports = 1;
    a.imports = 2;
    strcpy(a.dep[0].name,"Z");
    strcpy(a.dep[1].name,"A");
    assert(!put_interface(&BUF(iface),&a));

    Encoder e;
    Receipt ok, bad;
    assert(begin_proof(&e,BUF(proof),p.id) && step(&e,CONST,1,0) && step(&e,END,0,0));
    Job j = {.self=&p,.policy=policy(),.body=sha_finish(&e.body)};
    size_t size = e.buf.size;
    assert(replay(INPUT(proof,size,1),&j,&ok));
    assert(cache_hit(&ok,1,&j,ok.proof));
    for (size_t i = 0; i < size; ++i) {
        assert(!replay(INPUT(proof,i,1),&j,&bad) && !bad.valid);
        proof[i] ^= 128;
        assert(!replay(INPUT(proof,size,2),&j,&bad));
        proof[i] ^= 128;
    }
    Memory m = {proof,size,2,true};
    assert(!replay((Source){read_bytes,&m},&j,&bad));
    proof[size] = 0;
    assert(!replay(INPUT(proof,size+1,4096),&j,&bad));
    j.policy.bytes[0] ^= 1;
    assert(!replay(INPUT(proof,size,1),&j,&bad) && !cache_hit(&ok,1,&j,ok.proof));
    j.policy = policy();
    j.body.bytes[0] ^= 1;
    assert(!replay(INPUT(proof,size,1),&j,&bad) && !cache_hit(&ok,1,&j,ok.proof));
    j.body.bytes[0] ^= 1;
    proof[37] = 129; /* overlong encoding of 1 */
    assert(!replay(INPUT(proof,size+1,1),&j,&bad));
    memset(proof+37,0x80,9); proof[46] = 2; proof[47] = END;
    assert(!replay(INPUT(proof,48,1),&j,&bad));
    proof[36] = 127;
    assert(!replay(INPUT(proof,48,1),&j,&bad));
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
        assert(begin_proof(&e,BUF(proof),caller.id));
        assert(step(&e,ARG,0,0) && step(&e,CALL,i == 4,i == 5) && step(&e,END,0,0));
        j.body = sha_finish(&e.body);
        j.n = i == 6 ? 0 : 1;
        if (i == 7) callee.id.bytes[0] ^= 1;
        Receipt r;
        assert(replay(INPUT(proof,e.buf.size,2),&j,&r) == (i == 0));
    }
}

static Word ns(void) {
    struct timespec t;
    assert(!clock_gettime(CLOCK_MONOTONIC,&t));
    return (Word)t.tv_sec * 1000000000 + t.tv_nsec;
}
static double median(double v[9]) {
    for (int i = 1; i < 9; ++i) {
        double x = v[i];
        int j = i;
        while (j && x < v[j-1]) { v[j] = v[j-1]; --j; }
        v[j] = x;
    }
    return v[4];
}
static void bench(void) {
    enum { N = 32768, HITS = 10000 };
    static uint8_t proof[16*N];
    uint8_t iface[512];
    Public p;
    Interface a = module('X');
    a.fn[0].hi = 4;
    a.fn[0].fuel = 1+4*N;
    pack(&a,&p,BUF(iface));
    Encoder e;
    assert(begin_proof(&e,BUF(proof),p.id) && step(&e,ARG,0,0));
    for (size_t i = 0; i < N; ++i) {
        Word x = i%1024;
        assert(step(&e,CONST,x,0) && step(&e,ADD,0,0));
        assert(step(&e,CONST,x,0) && step(&e,SUB,0,0));
        assert(step(&e,RANGE,0,4));
    }
    assert(step(&e,END,0,0));
    Job j = {.self=&p,.policy=policy(),.body=sha_finish(&e.body)};
    size_t bytes = e.buf.size;
    Digest id = sha_bytes(proof,bytes);
    Receipt r;
    double full[9], hot[9], rehash[9];
    assert(replay(INPUT(proof,bytes,1),&j,&r));
    for (int i = 0; i < 9; ++i) {
        Word start = ns();
        assert(replay(INPUT(proof,bytes,4096),&j,&r));
        full[i] = ns()-start;
        start = ns();
        for (int k = 0; k < HITS; ++k) assert(cache_hit(&r,1,&j,id));
        hot[i] = (double)(ns()-start)/HITS;
        start = ns();
        assert(cache_hit(&r,1,&j,sha_bytes(proof,bytes)));
        rehash[i] = ns()-start;
    }
    double replay_ns = median(full), hit_ns = median(hot), hash_ns = median(rehash);
    printf("proof_bytes=%zu\nproof_steps=%d\n",bytes,5*N+1);
    printf("bytes_per_proof_step=%.6f\n",(double)bytes/(5*N+1));
    printf("decode_mb_s=%.6f\n",1e3*bytes/replay_ns);
    printf("replay_ns=%.0f\ncache_hit_ns=%.3f\nrehash_hit_ns=%.0f\n",replay_ns,hit_ns,hash_ns);
    printf("cache_hit_speedup=%.6f\ncas_hit_speedup=%.6f\n",replay_ns/hash_ns,replay_ns/hit_ns);
}

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1],"fixtures")) {
        build(-1,NONE,true);
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1],"digests")) {
        uint8_t b[4096];
        for (size_t i = 0; i < sizeof b; ++i) b[i] = i;
        for (size_t n = 0; n <= sizeof b; ++n) {
            SHA256 s;
            sha_init(&s);
            for (size_t i = 0; i < n; i += 17) sha_write(&s,b+i,n-i > 17 ? 17 : n-i);
            Digest d = sha_finish(&s);
            assert(same(d,sha_bytes(b,n)));
            show(d); putchar('\n');
        }
        return 0;
    }
    malformed(); rules(); imported(); erasure();
    printf("invalidation_tests_passed=%d\n",invalidation());
    if (argc == 2 && !strcmp(argv[1],"bench")) bench();
    return 0;
}
