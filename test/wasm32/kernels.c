#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wasm.h"
#include "tables.h"

static int add(Fn *f, int b, Ins i) {
    if (b >= NB || f->n+1 >= NV) abort();
    if (b >= f->nb) f->nb = b+1;
    f->b[b].id[f->b[b].n++] = ++f->n;
    f->ins[f->n] = i;
    return f->n;
}
#define I(op,x,y,z,k) add(f,b,(Ins){op,{x,y,z},k})
#define A(i) I(ARG,0,0,0,i)
#define L(k) I(LIT,0,0,0,k)
#define U(op,x,k) I(op,x,0,0,k)
#define B(op,x,y) I(op,x,y,0,0)
#define P(x) B(PHI,x,0)
#define BACK(id,x) (f->ins[id].v[1] = (x))
#define GO(dst) I(JMP,0,0,0,dst)
#define BR(op,x,y,t,e) I(op,x,y,0,(t)|((e)<<8))
#define RETVAL(x) U(RET,x,0)
#define SUM(x,y) B(ADD,x,y)
#define DIFF(x,y) B(SUB,x,y)
#define MIX(x,y) B(XOR,x,y)
#define ROT(x,n) U(ROR32,x,n)
#define STORE(a,i,v) I(STORE32,a,i,v,0)
#define LOAD(a,i) B(LOAD32,a,i)
#define SWAP(x) I(CALL,x,0,0,2)

static void fib(Fn *f) {
    int b = 0, n = A(0), two = L(2);
    BR(BLT,n,two,1,2);
    b = 1; RETVAL(n);
    b = 2;
    int x = I(CALL,DIFF(n,L(1)),0,0,0);
    int y = I(CALL,DIFF(n,two),0,0,0);
    RETVAL(SUM(x,y));
}
static void quicksort(Fn *f) {
    int b = 0, a = A(0), lo = A(1), hi = A(2), one = L(1), zero = L(0);
    BR(BLT,DIFF(hi,lo),L(2),7,1);
    b = 1; int end = DIFF(hi,one), last = SUM(a,U(SHL,end,2));
    int pivot = LOAD(last,zero); GO(2);
    b = 2; int i = P(lo), j = P(lo), dst = SUM(a,U(SHL,i,2)); BR(BLT,j,end,3,6);
    b = 3; int ptr = SUM(a,U(SHL,j,2)), x = LOAD(ptr,zero); BR(BLT,x,pivot,4,5);
    b = 4; int tmp = LOAD(dst,zero);
    STORE(ptr,zero,tmp); STORE(dst,zero,x);
    int inc = SUM(i,one); GO(5);
    b = 5; BACK(i,B(PHI,i,inc)); BACK(j,SUM(j,one)); GO(2);
    b = 6; tmp = LOAD(dst,zero); STORE(last,zero,tmp); STORE(dst,zero,pivot);
    I(CALL,a,lo,i,0); I(CALL,a,SUM(i,one),hi,0); GO(7);
    b = 7; RETVAL(zero);
}
static void scan(Fn *f) {
    int b = 0, p = A(0), n = A(1), key = B(AND,A(2),L(255)), zero = L(0);
    int end = B(AND,n,L(-16)), splat = U(SPLAT8,key,0); GO(1);
    b = 1; int i = P(zero), acc = P(zero); BR(BLT,i,end,2,3);
    b = 2; int mask = U(MASK8,B(VEQ8,B(VLOAD,p,i),splat),0);
    BACK(acc,SUM(acc,U(POPCNT,mask,0))); BACK(i,SUM(i,L(16))); GO(1);
    b = 3; int j = P(i), total = P(acc); BR(BLT,j,n,4,5);
    b = 4; BACK(total,SUM(total,B(EQ32,B(LOAD8,p,j),key))); BACK(j,SUM(j,L(1))); GO(3);
    b = 5; RETVAL(total);
}
static void dot(Fn *f) {
    int b = 0, x = A(0), y = A(1), n = A(2), zero = L(0);
    int end = U(SHL,B(AND,n,L(-4)),2), z = U(SPLAT32,zero,0); GO(1);
    b = 1; int i = P(zero), acc = P(z); BR(BLT,i,end,2,3);
    b = 2; int prod = B(VMUL,B(VLOAD,x,i),B(VLOAD,y,i));
    BACK(acc,B(VADD,acc,prod)); BACK(i,SUM(i,L(16))); GO(1);
    b = 3; int total = U(LANE,acc,0);
    for (int k = 1; k < 4; ++k) total = SUM(total,U(LANE,acc,k));
    int base = U(SHR,i,2); GO(4);
    b = 4; int j = P(base), sum = P(total); BR(BLT,j,n,5,6);
    b = 5; BACK(sum,SUM(sum,B(MUL,LOAD(x,j),LOAD(y,j)))); BACK(j,SUM(j,L(1))); GO(4);
    b = 6; RETVAL(sum);
}
static void swap32(Fn *f) {
    int b = 0, x = A(0);
    int hi = B(AND,ROT(x,8),L(0xff00ff00));
    int lo = B(AND,ROT(x,24),L(0x00ff00ff));
    RETVAL(B(OR,hi,lo));
}
static void compress(Fn *f) {
    int b = 0, src = A(0), out = A(1), zero = L(0), one = L(1), w = L(288); GO(1);
    b = 1; int i = P(zero), x = LOAD(src,i);
    STORE(w,i,SWAP(x)); int inc = SUM(i,one); BACK(i,inc); BR(BLT,inc,L(16),1,2);
    b = 2; int j = P(inc);
    int a = LOAD(w,DIFF(j,L(15))), y = LOAD(w,DIFF(j,L(2)));
    int s0 = MIX(ROT(a,7),MIX(ROT(a,18),U(SHR,a,3)));
    int s1 = MIX(ROT(y,17),MIX(ROT(y,19),U(SHR,y,10)));
    int pair = SUM(LOAD(w,DIFF(j,L(16))),LOAD(w,DIFF(j,L(7))));
    STORE(w,j,SUM(pair,SUM(s0,s1)));
    int next = SUM(j,one); BACK(j,next); BR(BLT,next,L(64),2,3);
    b = 3; int init[8], v[8], r[8];
    for (int k = 0; k < 8; ++k) init[k] = LOAD(out,L(k));
    GO(4);
    b = 4; int t = P(zero);
    for (int k = 0; k < 8; ++k) v[k] = P(init[k]);
    int e = v[4], choose = MIX(v[6],B(AND,e,MIX(v[5],v[6])));
    int big1 = MIX(ROT(e,6),MIX(ROT(e,11),ROT(e,25)));
    int t1 = SUM(SUM(v[7],big1),SUM(choose,SUM(LOAD(zero,t),LOAD(w,t))));
    int big0 = MIX(ROT(v[0],2),MIX(ROT(v[0],13),ROT(v[0],22)));
    int major = B(OR,B(AND,v[0],v[1]),B(AND,MIX(v[0],v[1]),v[2]));
    for (int k = 1; k < 8; ++k) r[k] = v[k-1];
    r[0] = SUM(t1,SUM(big0,major)); r[4] = SUM(v[3],t1);
    for (int k = 0; k < 8; ++k) BACK(v[k],r[k]);
    int step = SUM(t,one); BACK(t,step); BR(BLT,step,L(64),4,5);
    b = 5;
    for (int k = 0; k < 8; ++k) STORE(out,L(k),SUM(init[k],r[k]));
    RETVAL(zero);
}
static void sha256(Fn *f) {
    int b = 0, src = A(0), n = A(1), out = A(2), zero = L(0);
    int size = B(AND,SUM(n,L(72)),L(-64)), end = SUM(src,size);
    int pad = SUM(SUM(src,n),L(1));
    I(STORE8,src,n,L(128),0); I(FILL,pad,zero,DIFF(end,pad),0);
    STORE(DIFF(end,L(8)),zero,SWAP(U(SHR,n,29)));
    STORE(DIFF(end,L(4)),zero,SWAP(U(SHL,n,3)));
    I(MEMCOPY,out,L(256),L(32),0); GO(1);
    b = 1; int p = P(src); I(CALL,p,out,0,1);
    int step = SUM(p,L(64)); BACK(p,step); BR(BLT,step,end,1,2);
    b = 2; int j = P(zero); STORE(out,j,SWAP(LOAD(out,j)));
    int next = SUM(j,L(1)); BACK(j,next); BR(BLT,next,L(8),2,3);
    b = 3; RETVAL(zero);
}

static void write_module(Module *m, WasmOptions opt) {
    uint8_t buf[8192], copy[8192]; WasmStats s;
    size_t n = wasm_compile(m, opt, buf, sizeof buf, &s);
    if (!n || n >= sizeof copy) abort();
    for (size_t cap = 0; cap < n; ++cap) {
        copy[cap] = 0xa5;
        if (wasm_compile(m,opt,copy,cap,NULL) || copy[cap] != 0xa5) abort();
    }
    if (wasm_compile(m,opt,copy,n,NULL) != n || memcmp(buf,copy,n)) abort();
    char path[80]; snprintf(path,sizeof path,"%s.wasm",opt.name);
    FILE *fp = fopen(path,"wb");
    if (!fp || fwrite(buf,1,n,fp) != n || fclose(fp)) abort();
    printf("%s: %zu B functions=%u blocks=%u loops=%u phis=%u stacked=%u dead=%u\n",
           opt.name,n,s.functions,s.blocks,s.loops,s.phis,s.stacked,s.dead);
}
/* This module uses u64 words, mutable fields, a two-input PHI,
   checked addressing, and a store. The JS oracle also checks both traps. */
static void wide(void) {
    Module m = {.n = 1}; Fn *f = m.fn;
    int b = 0, ptr = A(0), n = A(1), limit = A(2), zero = L(0);
    I(PUT,zero,0,0,0); GO(1);
    b = 1; int i = P(zero); BR(BLT,i,n,2,3);
    b = 2; B(BOUNDS,i,limit);
    int x = B(LOAD64,ptr,i), sum = SUM(I(GET,0,0,0,0),x);
    I(PUT,sum,0,0,0); I(STORE64,ptr,i,sum,0);
    U(CAN_INC,i,0); BACK(i,SUM(i,L(1))); GO(1);
    b = 3; U(CAN_INC,limit,0); RETVAL(I(GET,0,0,0,0));
    write_module(&m,(WasmOptions){.name="wide",.word64=1});
}
static void reachability(void) {
    Module m = {.n = 1}; Fn *f = m.fn;
    WasmOptions opt = {.name="dead"};
    uint8_t x[512], y[512]; WasmStats s;
    int b = 0, n = A(0); RETVAL(n);
    size_t live = wasm_compile(&m,opt,x,sizeof x,NULL);
    m.n = 2;
    f = &m.fn[1]; RETVAL(L(42));
    f = m.fn;
    --f->b[0].n; --f->n;
    B(MUL,n,L(0x4567)); RETVAL(n);
    b = 1; RETVAL(I(CALL,0,0,0,1));
    size_t all = wasm_compile(&m,opt,y,sizeof y,&s);
    if (!live || all != live || memcmp(x,y,all) || s.functions != 1 || s.blocks != 1 || s.dead != 4) abort();
    f->ins[4].v[0] = NV;
    if (wasm_compile(&m,opt,y,sizeof y,NULL)) abort();
}
static void invalid(void) {
    Module m = {.n = 1}; Fn *f = m.fn;
    WasmOptions opt = {.name="bad"};
    uint8_t out[256];
    int b = 0, value = L(1);
    RETVAL(value);
    if (!wasm_compile(&m,opt,out,sizeof out,NULL)) abort();
    opt.name = "memory";  /* collision with the implicit memory export */
    if (wasm_compile(&m,opt,out,sizeof out,NULL)) abort();
    opt.name = "bad";
    opt.bytes = 1;
    if (wasm_compile(&m,opt,out,sizeof out,NULL)) abort();
    opt.bytes = 0;
    static const Ins malformed[] = {
        {CALL,{0},NF}, {ARG,{0},3}, {LANE,{1},4}, {PHI,{1,1},0},
        {GET,{0},FIELDS}, {COPY,{0},0}, {ADD,{1,NV},0}, {RET,{1},0}
    };
    for (size_t i = 0; i < sizeof malformed / sizeof *malformed; ++i) {
        f->ins[value] = malformed[i];
        if (wasm_compile(&m,opt,out,sizeof out,NULL)) abort();
    }
}

int main(void) {
    invalid(); reachability(); wide();
    static const struct { const char *name; void (*make)(Fn *); } kernels[] = {
        {"fib",fib},{"qsort",quicksort},{"sha256",sha256},{"byte_scan",scan},{"simd_dot",dot}
    };
    for (unsigned k = 0; k < sizeof kernels / sizeof *kernels; ++k) {
        Module m = {.n = 1};
        WasmOptions opt = {.name = kernels[k].name};
        kernels[k].make(&m.fn[0]);
        if (kernels[k].make == sha256) {
            m.n = 3; compress(&m.fn[1]); swap32(&m.fn[2]);
            opt.data = (const uint8_t *)table; opt.bytes = sizeof table;
        }
        write_module(&m,opt);
    }
}
