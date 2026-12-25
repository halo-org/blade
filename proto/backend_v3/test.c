#define _GNU_SOURCE
#include <sys/mman.h>
#include "kernels.h"
#include <assert.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

static Word rng = 1901;
static Word random_word(void) {
    rng ^= rng << 13;
    rng ^= rng >> 7;
    rng ^= rng << 17;
    return rng;
}

static Image build(const Module *m, Tier tier) {
    Image img;
    int ok = compile(m,tier,&img);
    assert(ok == 0 && img.bytes && img.run && img.bytes <= img.capacity);
    return img;
}

enum { CASES = 2048 };

static void differential(enum Kernel k) {
    Module m;
    kernel(&m,k);
    Image dev = build(&m,DEV), rel = build(&m,RELEASE);
    if (k<=BTREE) {
        image_size(k,&dev,1);
        image_size(k,&rel,2);
    }
    Stats s = rel.stats;
    assert(s.coalesced || s.vector_bits);
    if (k <= BTREE) {
        assert(s.increments == 1 + (unsigned)(k == BTREE));
        assert(s.bounds == (unsigned)(k != FIB) + (unsigned)(k == BTREE));
    }
    if (k==QUICKSORT) assert(s.cmovs && s.rejected_recursive);
    if (k==DOT || k==SCAN || k==BTREE) assert(s.vector_bits);
    if (k==MIX) assert(s.rotates == 3 && s.formed == 3 && s.magic == 1 && s.inlined == 2);
    if (k == TAIL_SUM || k == QUICKSORT) assert(s.tail_jumps == 1);
    if (k == PICKER) assert(s.cmovs == 1 && s.leas >= 4);
    if (k == STRIDE) assert(s.hoisted_bounds == 1 && s.induction == 1);
    Image steps[AVX2];
    for (int i = 0; i < AVX2; ++i) assert(!compile_stage(&m,RELEASE,i,&steps[i]));
    if (k == FIB) assert(s.promoted == 2);
    if (k == MIX) assert(s.inlined && s.hoisted && s.folded && s.reduced);
    enum { N = 257 };
    Word data[N], rhs[N], copy[N], gold[N];
    uint32_t small[N], other[N], tree[16*N];
    for (int i=0;i<N;++i) {
        uint32_t bias = random_word() & 0xffffff;
        for (unsigned j=0;j<16;++j) tree[i*16+j] = j*0x10000000+bias;
    }
    for (int t = 0; t < CASES; ++t) {
        Word n = t <= N ? (Word)t : random_word() % (N+1);
        for (int i = 0; i < N; ++i) {
            Word v = random_word();
            if (t == N || t == N-1) v = t == N ? i : N-i;
            if (t == N-2) v = UINT64_MAX;
            if (t%7 == 1) v %= 7;
            data[i] = v; rhs[i] = random_word(); small[i] = v; other[i] = rhs[i];
        }
        Word a = (Word)data, b = n, c = random_word();
        switch (k) {
        case QUICKSORT:
            b = t <= N ? 0 : random_word() % (n+1);
            c = n;
            memcpy(gold,data,sizeof gold);
            a = (Word)gold;
            break;
        case FIB: a = n; break;
        case DOT: a = (Word)small; b = (Word)other; c = n; break;
        case BTREE:
            a = (Word)tree;
            if (t%5) c = (uint32_t)c;
            if (n && t%7 == 0) c = tree[random_word()%(16*n)];
            break;
        case SCAN:
            if (t % 4) c %= 256;
            if (n && t % 3 == 0) c = ((uint8_t *)data)[random_word()%n];
            break;
        case MIX: a = (Word)small; break;
        case TAIL_SUM: a = n; b = random_word(); break;
        case PICKER: a = random_word(); b = t % 7 ? random_word() : a; break;
        case STRIDE: a = n; b = random_word() >> 1; c = b+1; break;
        default: assert(0);
        }
        Word expected = reference[k](a,b,c);
        for (int tier = 0; tier < 2 + AVX2; ++tier) {
            if (k == QUICKSORT) { memcpy(copy,data,sizeof copy); a = (Word)copy; }
            Word actual = (tier < 2 ? (tier ? rel.run : dev.run) : steps[tier-2].run)(a,b,c);
            assert(actual == expected);
            if (k == QUICKSORT) assert(!memcmp(gold,copy,sizeof gold));
        }
    }
    printf("%-10s %d cases, dev=%zu B release=%zu B\n",names[k],CASES,dev.bytes,rel.bytes);
    for (int i = 0; i < AVX2; ++i) dispose(&steps[i]);
    dispose(&dev); dispose(&rel);
}

static void traps(Entry f, Word x, Word y) {
    pid_t pid = fork();
    assert(pid >= 0);
    if (!pid) {
        f(x,y,0);
        _exit(0);
    }
    int status;
    assert(waitpid(pid,&status,0) == pid);
    assert(WIFSIGNALED(status) && WTERMSIG(status) == SIGILL);
}

#define ADDI(b,op,x,y,z,k) append(f,b,(Ins){op,{x,y,z},k})
static void proofs(void) {
    /* b2 also has a predecessor outside the proven edge. Check placement
     * must respect joins and the actual SSA ids, not just block ordering. */
    Module m = {.n=1};
    Fn *f = m.fn;
    int x = ADDI(0,ARG,0,0,0,0), y = ADDI(0,ARG,0,0,0,1);
    append(f,0,branch(BLT,x,y,1,2));
    ADDI(1,BOUNDS,x,y,0,0);
    ADDI(1,CAN_INC,x,0,0,0);
    ADDI(1,CAN_INC,y,0,0,0);
    ADDI(1,JMP,0,0,0,2);
    int p = ADDI(2,PHI,y,x,0,0);
    ADDI(2,CAN_INC,x,0,0,0);
    ADDI(2,BOUNDS,x,y,0,0);
    ADDI(2,RET,p,0,0,0);
    for (int t = 0; t < 2; ++t) {
        Image img = build(&m,t);
        assert(img.stats.bounds == (unsigned)t && img.stats.increments == (unsigned)t);
        assert(img.run(8,9,0) == 8);
        traps(img.run,9,9);
        traps(img.run,UINT64_MAX,4);
        traps(img.run,3,UINT64_MAX);
        dispose(&img);
    }
}

static void critical_edge(void) {
    Module m = {.n=1};
    Fn *f = m.fn;
    int x = ADDI(0,ARG,0,0,0,0), y = ADDI(0,ARG,0,0,0,1);
    int yes = ADDI(0,LIT,0,0,0,0x12345678abcdefUL);
    append(f,0,branch(BLT,x,y,2,1));
    int no = ADDI(1,LIT,0,0,0,19);
    ADDI(1,JMP,0,0,0,2);
    int p = ADDI(2,PHI,yes,no,0,0);
    ADDI(2,RET,p,0,0,0);
    for (int t = 0; t < 2; ++t) {
        Image img = build(&m,t);
        assert(img.run(7,8,0) == 0x12345678abcdefUL);
        assert(img.run(8,7,0) == 19);
        dispose(&img);
    }
    Image out;
    f->ins[p].v[0] = no; /* This definition cannot reach the critical edge. */
    assert(compile(&m,DEV,&out) && compile(&m,RELEASE,&out));
    f->ins[p].v[0] = yes;
    f->ins[x].k = 3;
    assert(compile(&m,DEV,&out) && compile(&m,RELEASE,&out));
    f->ins[x].k = 0;
    ADDI(3,RET,x,0,0,0); /* unreachable */
    assert(compile(&m,DEV,&out) && compile(&m,RELEASE,&out));
}

static void pressure(void) {
    /* More live values across a non-inlineable call than saved registers. */
    Module m;
    pressure_case(&m);
    for (int t = 0; t < 2; ++t) {
        Image img = build(&m,t);
        if (t) assert(img.stats.spills >= 34 && img.stats.common == 1);
        for (int j = 0; j < 500; ++j) {
            Word a = random_word(), b = random_word() >> 1;
            Word expected = b-a + 2*(a+b);
            for (int k = 1; k <= 40; ++k) expected ^= a+k;
            assert(img.run(a,b,0) == expected);
        }
        dispose(&img);
    }
}

static void expressions(void) {
    for (int test = 0; test < 256; ++test) {
        Module m = {.n=1};
        Fn *f = m.fn;
        Word v[NV] = {0};
        for (int a = 0; a < 3; ++a) v[ADDI(0,ARG,0,0,0,a)] = random_word();
        for (int j = 0; j < 80; ++j) {
            int x = f->n, y = 1 + random_word()%f->n;
            Word k = random_word(), a = v[x], b = v[y], z;
            Op op = ADD + random_word() % (ROR32-ADD+1);
            if (j%8 == 0) {
                y = ADDI(0,LIT,0,0,0,k);
                v[y] = b = k;
            }
            k = 0;
            switch (op) {
            case ADD: z = a+b; break;
            case SUB: z = a-b; break;
            case MUL: z = a*b; break;
            case XOR: z = a^b; break;
            case OR: z = a | b; break;
            case SHL32: y = 0; k = b%32; z = (uint32_t)a << k; break;
            case SHR32: y = 0; k = b%32; z = (uint32_t)a >> k; break;
            case ULT: z = a < b; break;
            case UDIV: y = 0; k = b ? b : 1; z = a/k; break;
            case ADD32: z = (uint32_t)(a+b); break;
            case SHL: y = 0; k = b%64; z = a << k; break;
            case ROR32:
                y = 0; k = b%32;
                z = (uint32_t)(((a << 32) | (uint32_t)a) >> k);
                break;
            default: assert(0);
            }
            v[ADDI(0,op,x,y,0,k)] = z;
        }
        int last = f->n;
        ADDI(0,RET,last,0,0,0);
        for (int t = 0; t < 2; ++t) {
            Image img = build(&m,t);
            assert(img.run(v[1],v[2],v[3]) == v[last]);
            dispose(&img);
        }
    }
}

static void deep_tail(void) {
    Module m = {.n=1};
    Fn *f = m.fn;
    int n = ADDI(0,ARG,0,0,0,0), x = ADDI(0,ARG,0,0,0,1), y = ADDI(0,ARG,0,0,0,2);
    int zero = ADDI(0,LIT,0,0,0,0), one = ADDI(0,LIT,0,0,0,1);
    append(f,0,branch(BEQ,n,zero,1,2));
    ADDI(1,RET,x,0,0,0);
    int next = ADDI(2,SUB,n,one,0,0);
    int call = ADDI(2,CALL,next,y,x,0);
    int ret = ADDI(2,RET,call,0,0,0);
    Image img = build(&m,RELEASE);
    assert(img.stats.tail_jumps == 1);
    assert(img.run(2000001,4,5) == 5 && img.run(2000000,4,5) == 4);
    dispose(&img);
    // A call whose result is ignored in a function with nonuniform exits
    // is not a tail call, even if it is next to the return instruction.
    f->ins[ret].v[0] = one;
    img = build(&m,RELEASE);
    assert(!img.stats.tail_jumps && img.run(3,7,9) == 1);
    dispose(&img);
}

static void reversed_select(void) {
    Module m = {.n=1};
    Fn *f = m.fn;
    int x = ADDI(0,ARG,0,0,0,0), y = ADDI(0,ARG,0,0,0,1);
    int big = ADDI(0,LIT,0,0,0,UINT64_MAX);
    append(f,0,branch(BEQ,x,y,2,1));
    ADDI(1,JMP,0,0,0,3);
    ADDI(2,JMP,0,0,0,3);
    int p = ADDI(3,PHI,big,x,0,0);
    ADDI(3,RET,p,0,0,0);
    Image img = build(&m,RELEASE);
    assert(img.stats.cmovs == 1 && img.run(3,3,0) == 3 && img.run(3,4,0) == UINT64_MAX);
    dispose(&img);
}

static void guard_placement(void) {
    Module m;
    kernel(&m,STRIDE);
    Image img = build(&m,RELEASE);
    assert(img.stats.hoisted_bounds == 1);
    traps(img.run,0,5);
    dispose(&img);
    // Move exactly the same guard into the conditionally executed body.
    Block *head = &m.fn[0].b[1], *body = &m.fn[0].b[2];
    int guard = head->id[head->n-2];
    assert(m.fn[0].ins[guard].op == BOUNDS);
    head->id[head->n-2] = head->id[head->n-1];
    --head->n;
    memmove(body->id+1,body->id,body->n*sizeof(int));
    body->id[0] = guard;
    ++body->n;
    img = build(&m,RELEASE);
    assert(!img.stats.hoisted_bounds && img.run(0,5,0) == 0);
    traps(img.run,4,5);
    dispose(&img);
}

static void reverse_loop(void) {
    // Non-layout order, backedge in predecessor slot zero, wrapping scale.
    Module m = {.n=1};
    Fn *f = m.fn;
    int n = ADDI(0,ARG,0,0,0,0), zero = ADDI(0,LIT,0,0,0,0);
    int one = ADDI(0,LIT,0,0,0,1), factor = ADDI(0,LIT,0,0,0,UINT64_MAX-2);
    ADDI(0,JMP,0,0,0,2);
    ADDI(2,JMP,0,0,0,3);
    int i = ADDI(3,PHI,0,one,0,0), sum = ADDI(3,PHI,0,zero,0,0);
    append(f,3,branch(BLT,i,n,1,4));
    int product = ADDI(1,MUL,i,factor,0,0);
    f->ins[sum].v[0] = ADDI(1,ADD,sum,product,0,0);
    f->ins[i].v[0] = ADDI(1,ADD,i,one,0,0);
    ADDI(1,JMP,0,0,0,3);
    ADDI(4,RET,sum,0,0,0);
    Image img = build(&m,RELEASE);
    assert(img.stats.induction == 1);
    for (Word k = 0; k < 256; ++k)
        assert(img.run(k,0,0) == (k*(k-1)/2)*(UINT64_MAX-2));
    dispose(&img);
}

static void division(void) {
    for (unsigned i=0;i<192;++i) {
        Word power=UINT64_C(1)<<(i%64);
        Word k=i<64 ? power : i<128 ? power+1 : random_word()|1;
        Module m={.n=1};
        Fn *f=m.fn;
        int x=ADDI(0,ARG,0,0,0,0), z=ADDI(0,ARG,0,0,0,2);
        int q=ADDI(0,UDIV,x,0,0,k);
        int out=ADDI(0,XOR,q,z,0,0);
        ADDI(0,RET,out,0,0,0);
        Image dev=build(&m,DEV), rel=build(&m,RELEASE);
        assert(rel.stats.magic == !!(k & (k-1)));
        for (int j=0;j<256;++j) {
            Word v=j==0 ? 0 : j==1 ? UINT64_MAX : j==2 ? k : j==3 ? k-1 :
                   j==4 ? k+1 : j==5 ? (UINT64_MAX/k)*k : random_word();
            Word live=random_word(), expected=(v/k)^live;
            assert(dev.run(v,0,live)==expected && rel.run(v,0,live)==expected);
        }
        dispose(&dev); dispose(&rel);
        f->ins[q].k=0;
        assert(compile(&m,RELEASE,&rel));
    }
}

// Calls around a three-function cycle must not expand the SCC. In
// particular both single-block forwarding functions look inlineable.
static void scc(void) {
    Module m={.n=3};
    Fn *f=m.fn;
    int n=ADDI(0,ARG,0,0,0,0), zero=ADDI(0,LIT,0,0,0,0);
    append(f,0,branch(BEQ,n,zero,1,2));
    ADDI(1,RET,n,0,0,0);
    int one=ADDI(2,LIT,0,0,0,1), next=ADDI(2,SUB,n,one,0,0);
    int y=ADDI(2,CALL,next,next,next,1), plus=ADDI(2,ADD,y,one,0,0);
    ADDI(2,RET,plus,0,0,0);
    for (int i=1;i<=2;++i) {
        f=&m.fn[i];
        n=ADDI(0,ARG,0,0,0,0);
        int value=ADDI(0,CALL,n,n,n,(i+1)%3);
        ADDI(0,RET,value,0,0,0);
    }
    Image img=build(&m,RELEASE);
    assert(!img.stats.inlined && img.stats.rejected_recursive==3);
    for (unsigned i=0;i<64;++i) assert(img.run(i,0,0)==i);
    dispose(&img);
}

// End every slice immediately before PROT_NONE. JIT loads are not ASan
// instrumented; guard pages cover scalar and packed tails including n=0.
static void vector_guards(void) {
    size_t page=sysconf(_SC_PAGESIZE);
    unsigned char *base=mmap(NULL,2*page,PROT_NONE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    assert(base!=MAP_FAILED && !mprotect(base,page,PROT_READ|PROT_WRITE));
    for (int i=DOT;i<=BTREE;++i) {
        if (i==MIX) continue;
        Module m;
        kernel(&m,i);
        if (i==BTREE) { m.fn[0]=m.fn[1]; m.n=1; }
        Image dev=build(&m,DEV);
        int top=__builtin_cpu_supports("avx2") ? AVX2 : SSE2;
        for (int stage=SSE2;stage<=top;++stage) {
            Image img;
            assert(!compile_stage(&m,RELEASE,stage,&img));
            assert(img.stats.vector_bits==(stage==SSE2 ? 128u : 256u));
            for (unsigned n=0;n<=129;++n) {
                size_t bytes=n*(i==SCAN ? 1 : 4);
                unsigned char *a=base+page-bytes;
                memset(a,0,bytes);
                for (unsigned j=0;j<4;++j) {
                    if (bytes && j) a[bytes-1]=255;
                    Word arg=i==DOT ? (Word)a : n;
                    Word key=i==DOT ? n : j==2 ? UINT64_MAX : i==SCAN ? 255 : 123;
                    Word expected=dev.run((Word)a,arg,key);
                    assert(img.run((Word)a,arg,key)==expected);
                }
            }
            dispose(&img);
        }
        dispose(&dev);
        // Rotating ABI inputs must not change vectorization decisions.
        for (int id=1;id<=m.fn->n;++id) if (m.fn->ins[id].op==ARG)
            m.fn->ins[id].k=(m.fn->ins[id].k+1)%3;
        Image permuted=build(&m,RELEASE);
        assert(permuted.stats.vector_bits);
        Word ptr=(Word)(base+page-128);
        Word x=i==DOT ? ptr : 32, y=i==DOT ? 32 : 255;
        Image scalar=build(&m,DEV);
        assert(permuted.run(y,ptr,x)==scalar.run(y,ptr,x));
        dispose(&permuted); dispose(&scalar);
        // A change of step invalidates the shape proof and must fall back.
        for (int id=1;id<=m.fn->n;++id)
            if (m.fn->ins[id].op==LIT && m.fn->ins[id].k==1) m.fn->ins[id].k=2;
        Image plain=build(&m,RELEASE);
        assert(!plain.stats.vector_bits);
        dispose(&plain);
    }
    assert(!munmap(base,2*page));
}

int main(void) {
    struct rlimit core = {0,0};
    assert(!setrlimit(RLIMIT_CORE,&core));
    for (int k = 0; k < KERNELS; ++k) differential(k);
    proofs();
    critical_edge();
    pressure();
    expressions();
    deep_tail();
    reversed_select();
    guard_placement();
    reverse_loop();
    scc();
    division();
    vector_guards();
    printf("diff_tests_passed,%d\n",CASES*KERNELS);
    puts("OK: native equivalence, check traps, SSA rejection, edges, calls, spills, expressions");
}
