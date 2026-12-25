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

static void differential(enum Kernel k) {
    Module m;
    kernel(&m,k);
    Image dev = build(&m,DEV), rel = build(&m,RELEASE);
    Stats s = rel.stats;
    assert(rel.bytes < dev.bytes && s.coalesced && s.dead && s.immediates);
    assert(s.increments == 1 && s.bounds == (unsigned)(k != FIB));
    if (k == FIB) assert(s.promoted == 2);
    if (k == MIX) assert(s.inlined && s.hoisted && s.folded && s.reduced);
    enum { N = 257, CASES = 2048 };
    Word data[N], rhs[N], copy[N], gold[N];
    uint32_t small[N];
    for (int t = 0; t < CASES; ++t) {
        Word n = t <= N ? (Word)t : random_word() % (N+1);
        for (int i = 0; i < N; ++i) {
            Word v = random_word();
            if (t == N || t == N-1) v = t == N ? i : N-i;
            if (t == N-2) v = UINT64_MAX;
            if (t%7 == 1) v %= 7;
            data[i] = v; rhs[i] = random_word(); small[i] = v;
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
        case DOT: b = (Word)rhs; c = n; break;
        case SCAN:
            if (t % 4) c %= 256;
            if (n && t % 3 == 0) c = ((uint8_t *)data)[random_word()%n];
            break;
        case MIX: a = (Word)small; break;
        default: assert(0);
        }
        Word expected = reference[k](a,b,c);
        for (int tier = 0; tier < 2; ++tier) {
            if (k == QUICKSORT) { memcpy(copy,data,sizeof copy); a = (Word)copy; }
            Word actual = (tier ? rel.run : dev.run)(a,b,c);
            assert(actual == expected);
            if (k == QUICKSORT) assert(!memcmp(gold,copy,sizeof gold));
        }
    }
    printf("%-10s %d cases, dev=%zu B release=%zu B\n",names[k],CASES,dev.bytes,rel.bytes);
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
    Module m = {.n=2};
    Fn *f = m.fn;
    int x = ADDI(0,ARG,0,0,0,0), y = ADDI(0,ARG,0,0,0,1);
    int v[40];
    for (int j = 0; j < 40; ++j) {
        int k = ADDI(0,LIT,0,0,0,j+1);
        v[j] = ADDI(0,ADD,x,k,0,0);
    }
    int first = ADDI(0,ADD,x,y,0,0), second = ADDI(0,ADD,y,x,0,0);
    int r = ADDI(0,CALL,y,x,y,1);
    r = ADDI(0,ADD,r,first,0,0);
    r = ADDI(0,ADD,r,second,0,0);
    for (int j = 0; j < 40; ++j) r = ADDI(0,XOR,r,v[j],0,0);
    ADDI(0,RET,r,0,0,0);
    f = m.fn+1;
    x = ADDI(0,ARG,0,0,0,0); y = ADDI(0,ARG,0,0,0,1);
    ADDI(0,CAN_INC,x,0,0,0);
    int result = ADDI(0,SUB,x,y,0,0);
    ADDI(0,RET,result,0,0,0);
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

int main(void) {
    struct rlimit core = {0,0};
    assert(!setrlimit(RLIMIT_CORE,&core));
    for (int k = 0; k < KERNELS; ++k) differential(k);
    proofs();
    critical_edge();
    pressure();
    expressions();
    puts("OK: native equivalence, check traps, SSA rejection, edges, calls, spills, expressions");
}
