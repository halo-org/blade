#include "mir.h"
#include <assert.h>

// Call takes one word in RDI. Its immediate selects a target (0 = self).
// LOAD/STORE use a base and byte displacement. Word size does not affect
// GPR interference: e.g. SHA rounds use 32-bit operations, pointers 64.
static int cur;
static int emit(Op op, int x, int y, int imm) {
    assert(n+1 < N);
    ir[++n] = (Inst){op,x,y,imm};
    block[cur].last = n;
    return n;
}
static int lit(int x) { return emit(IMM,0,0,x); }
static int load(int ptr, int offset) { return emit(LOAD,ptr,0,offset); }
static void store(int ptr, int off, int v) { emit(STORE,ptr,v,off); }
static int call(int p, int target) { return emit(CALL,p,0,target); }
static int op(Op t, int x, int y) { return emit(t,x,y,0); }
static int add(int x, int y) { return op(ADD,x,y); }
static int sub(int x, int y) { return op(SUB,x,y); }
static int mul(int x, int y) { return op(IMUL,x,y); }
static int phi(int x) { return op(PHI,x,0); }
static void back(int p, int v) { ir[p].y = v; }
static void ret(int x) { op(RET,x,0); }
static void start(int depth) {
    cur = nb++;
    block[cur].first = n+1;
    block[cur].depth = depth;
}
static void link_to(int to) {
    assert(block[cur].ns < 2 && block[to].np < 2);
    block[cur].succ[block[cur].ns++] = to;
    block[to].pred[block[to].np++] = cur;
}
static void jump(int to) { op(JMP,0,0); link_to(to); }
static void branch(int x, int yes, int no) { op(BR,x,0); link_to(yes); link_to(no); }

static int sigma(int x, int a, int b, int c, Op tail) {
    int u = emit(ROR,x,0,a), v = emit(ROR,x,0,b);
    int w = emit(tail,x,0,c);
    return op(XOR,op(XOR,u,v),w);
}

static void sha256(int p) {
    // Packed context: eight state words, sixteen input words, 64 constants.
    int v[8], init[8], w[64];
    for (int i = 0; i < 8; ++i) init[i] = v[i] = load(p,4*i);
    for (int i = 0; i < 16; ++i) w[i] = load(p,32+4*i);
    for (int i = 0; i < 64; ++i) {
        if (i >= 16) {
            int u = sigma(w[i-15],7,18,3,SHR), z = sigma(w[i-2],17,19,10,SHR);
            int lo = add(w[i-16],u), hi = add(w[i-7],z);
            w[i] = add(lo,hi);
        }
        int ch = op(XOR,v[6],op(AND,v[4],op(XOR,v[5],v[6])));
        int s1 = sigma(v[4],6,11,25,ROR);
        int ki = load(p,96+4*i);
        int t1 = add(add(add(add(v[7],s1),ch),w[i]),ki);
        int ab = op(AND,v[0],v[1]), either = op(OR,v[0],v[1]);
        int maj = op(OR,ab,op(AND,v[2],either));
        int t2 = add(sigma(v[0],2,13,22,ROR),maj);
        for (int j = 7; j; --j) v[j] = v[j-1];
        v[4] = add(v[4],t1);
        v[0] = add(t1,t2);
    }
    for (int i = 0; i < 8; ++i) store(p,4*i,add(init[i],v[i]));
    ret(p);
}

static void matmul(int p) {
    int a = load(p,0), b = load(p,8), c = load(p,16), size = load(p,24);
    int zero = lit(0), word = lit(8), stride = mul(size,word);
    jump(1);
    start(1);
    int i = phi(zero);
    int row = mul(i,stride);
    jump(2);
    start(2);
    int j = phi(zero);
    int col = mul(j,word);
    jump(3);
    start(3);
    int k = phi(zero), acc = phi(zero);
    int u = load(add(a,add(row,mul(k,word))),0);
    int v = load(add(b,add(mul(k,stride),col)),0);
    int sum = add(acc,mul(u,v)), kn = add(k,lit(1));
    back(k,kn); back(acc,sum);
    branch(sub(size,kn),3,4);
    start(2);
    store(add(c,add(row,col)),0,sum);
    int jn = add(j,lit(1));
    back(j,jn);
    branch(sub(size,jn),2,5);
    start(1);
    int in = add(i,lit(1));
    back(i,in);
    branch(sub(size,in),1,6);
    start(0);
    ret(c);
}

static void parser(int stream) {
    // Recursive prefix expression evaluator. Token nodes have kind, value,
    // and next pointer. Advance the shared cursor before descending.
    int node = load(stream,0), kind = load(node,0), val = load(node,8);
    store(stream,0,load(node,16));
    branch(kind,1,2);
    start(0);
    int left = call(stream,0), right = call(stream,0);
    branch(sub(kind,lit(1)),3,4);
    start(0);
    ret(val);
    start(0);
    ret(mul(left,right));
    start(0);
    ret(add(left,right));
}

static void dot(int p) {
    int x = load(p,0), y = load(p,8), len = load(p,16), z = lit(0), s[12];
    jump(1);
    start(1);
    int i = phi(z);
    for (int j = 0; j < 12; ++j) s[j] = phi(z);
    int u = add(x,i), v = add(y,i);
    for (int j = 0; j < 12; ++j) {
        int a = load(u,8*j), b = load(v,8*j);
        back(s[j],add(s[j],mul(a,b)));
    }
    int next = add(i,lit(96));
    back(i,next);
    branch(sub(len,next),1,2);
    start(0);
    int sum = z;
    for (int j = 0; j < 12; ++j) sum = add(sum,ir[s[j]].y);
    ret(sum);
}

static void scan(int p) {
    int text = load(p,0), table = load(p,8), z = lit(0), mask = lit(7);
    jump(1);
    start(1);
    int ptr = phi(text), state = phi(z), hash = phi(z);
    int ch = load(ptr,0), tag = load(add(table,ch),0);
    int code = op(AND,tag,mask), next = op(OR,op(SHL,state,code),tag);
    int h = op(XOR,add(hash,ch),next);
    back(ptr,add(ptr,lit(1))); back(state,next); back(hash,h);
    branch(ch,1,2);
    start(0);
    ret(h);
}

static void decimal(int p) {
    int value = load(p,0), buf = load(p,8), ten = lit(10), ascii = lit(48);
    jump(1);
    start(1);
    int x = phi(value), end = phi(buf);
    int q = op(DIV,x,ten), rem = sub(x,op(MUL,q,ten));
    int ptr = sub(end,lit(1));
    store(ptr,0,add(rem,ascii));
    back(end,ptr); back(x,q);
    branch(q,1,2);
    start(0);
    ret(ptr);
}

static void dispatch(int vm) {
    int code = load(vm,0), stack = load(vm,8), initial = load(vm,16);
    jump(1);
    start(1);
    int pc = phi(code), acc = phi(initial);
    int kind = load(pc,0), arg = load(pc,8);
    branch(kind,2,3);
    start(1);
    int product = mul(acc,load(add(stack,arg),0));
    jump(4);
    start(1);
    int result = call(add(acc,arg),1);
    jump(4);
    start(1);
    int r = op(PHI,product,result), next = add(pc,lit(16));
    back(pc,next); back(acc,r);
    branch(load(next,0),1,5);
    start(0);
    ret(r);
}

static void stencil(int p) {
    int src = load(p,0), dst = load(p,8), stride = load(p,16), z = lit(0), coeff[9];
    for (int i = 0; i < 9; ++i) coeff[i] = load(p,24+8*i);
    jump(1);
    start(1);
    int j = phi(z), sum = z;
    int row = add(src,j);
    for (int i = 0; i < 9; ++i) {
        if (i == 3 || i == 6) row = add(row,stride);
        sum = add(sum,mul(load(row,8*(i%3)),coeff[i]));
    }
    store(add(dst,j),0,sum);
    int next = add(j,lit(8));
    back(j,next);
    branch(sub(next,stride),1,2);
    start(0);
    ret(dst);
}

static void transpose(int p) {
    // In-place 6x6 word transpose: all source loads precede stores.
    int v[36];
    for (int i = 0; i < 36; ++i) v[i] = load(p,8*i);
    for (int i = 0; i < 36; ++i) store(p,8*i,v[(i%6)*6+i/6]);
    ret(p);
}

static void callback(int p) {
    int src = load(p,0), len = load(p,8), scale = load(p,16), z = lit(0);
    int u = load(p,24), v = load(p,32), w = load(p,40);
    jump(1);
    start(1);
    int i = phi(z), a = phi(u), b = phi(v), c = phi(w), sum = phi(z);
    int x = load(add(src,i),0), y = op(SHL,x,op(AND,a,lit(31)));
    int result = call(op(DIV,y,scale),2);
    int next = add(i,lit(8)), s = add(sum,result);
    back(i,next); back(a,b); back(b,c); back(c,a); back(sum,s);
    branch(sub(len,next),1,2);
    start(0);
    ret(s);
}

const char *const names[] = {"sha256", "matmul", "parser", "dot12", "scan", "decimal",
                             "dispatch", "stencil", "transpose", "callback", NULL};
void build(int which) {
    static void (*const kernels[])(int) = {sha256,matmul,parser,dot,scan,decimal,
                                          dispatch,stencil,transpose,callback};
    n = nb = 0;
    memset(block, 0, sizeof block);
    start(0);
    kernels[which](emit(ARG,0,0,0));
}

static unsigned next(unsigned *seed) {
    *seed = *seed * 1664525u + 1013904223u;
    return *seed >> 8;
}

// Deterministic pressure, repeated operands, self-loops and phi cycles.
void stress(unsigned seed) {
    int width = 2 + seed%26, state[28], carry[28];
    n = nb = 0;
    memset(block,0,sizeof block);
    start(0);
    int p = emit(ARG,0,0,0), rounds = lit(32), one = lit(1);
    for (int i = 0; i < width; ++i) state[i] = load(p,i*8);
    jump(1);
    start(1);
    int count = phi(rounds);
    for (int i = 0; i < width; ++i) carry[i] = state[i] = phi(state[i]);
    for (int i = 0; i < 64; ++i) {
        int j = next(&seed)%width;
        int x = state[j], y = state[next(&seed)%width];
        static const Op ops[] = {ADD,SUB,XOR,AND,OR,IMUL,SHL,MUL,DIV,CALL};
        Op t = ops[next(&seed)%10];
        if (t == DIV) y = op(OR,y,one);
        state[j] = t == CALL ? call(x,1) : op(t,x,y);
    }
    for (int i = 0; i < width; ++i) back(carry[i],state[(i+1)%width]);
    int left = sub(count,one);
    back(count,left);
    branch(left,1,2);
    start(0);
    for (int i = 0; i < width; ++i) store(p,i*8,state[i]);
    ret(p);
}
